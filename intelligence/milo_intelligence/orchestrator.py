"""Runs one conversation turn: text in, tool calls and speech out.

This is the only place the model is called, and the model's only way to affect
anything is to return a tool call that the ToolRegistry then validates and
runs. Typed requests from the app enter at handle_text(). Spoken requests enter
at listen_once(), which ends by calling handle_text().
"""

from __future__ import annotations

import enum
import time
from dataclasses import dataclass, field
from typing import Callable

from . import prompts
from .events import (
    AssistantMessage,
    Message,
    TextDelta,
    ToolCall,
    ToolCallRequested,
    ToolResult,
    ToolResultsMessage,
    UserMessage,
)
from .intelligence_log import (
    IntelligenceError,
    IntelligenceInfo,
    LoggerManager,
    SafeReporter,
)
from .interfaces import (
    AudioSink,
    AudioSource,
    EndpointDetector,
    LanguageModel,
    SpeechToText,
    TextToSpeech,
    WakeWordDetector,
)
from .latency import TurnTrace
from .safety import is_stop_command
from .sentences import SentenceSplitter
from .speech import SpeechQueue
from .tools import STOP_TOOL, ToolRegistry


class State(enum.Enum):
    IDLE = "idle"
    LISTENING = "listening"
    THINKING = "thinking"
    SPEAKING = "speaking"


@dataclass
class TurnResult:
    heard: str
    spoken: list[str] = field(default_factory=list)
    tool_results: list[ToolResult] = field(default_factory=list)
    trace: TurnTrace = field(default_factory=TurnTrace)
    reflex: bool = False  # handled by the stop reflex, without the model
    error: str | None = None


class Orchestrator:
    def __init__(
        self,
        *,
        model: LanguageModel,
        tools: ToolRegistry,
        tts: TextToSpeech,
        sink: AudioSink,
        system_prompt: str = prompts.DEFAULT_SYSTEM_PROMPT,
        context: Callable[[], str] | None = None,
        max_tool_rounds: int = 4,
        max_history_turns: int = 10,
        on_state: Callable[[State], None] | None = None,
        clock: Callable[[], float] = time.monotonic,
        logger: LoggerManager | None = None,
    ) -> None:
        self._reporter = SafeReporter(logger)
        self._model = model
        self._tools = tools
        self._tts = tts
        self._sink = sink
        self._system_prompt = system_prompt
        # Live facts for the model, such as "MILO is currently in: Kitchen."
        self._context = context
        self._max_tool_rounds = max_tool_rounds
        self._max_history_turns = max_history_turns
        self._on_state = on_state
        self._clock = clock
        self.state = State.IDLE
        self.history: list[Message] = []

    # -- Typed or already-transcribed requests ------------------------------ #

    async def handle_text(self, text: str, trace: TurnTrace | None = None) -> TurnResult:
        trace = trace or TurnTrace(self._clock)
        trace.mark("start")
        result = TurnResult(heard=text, trace=trace)
        speech = SpeechQueue(self._tts, self._sink, trace, self._reporter)
        try:
            if is_stop_command(text):
                await self._stop_reflex(result, speech)
            else:
                await self._converse(text, result, speech)
        finally:
            if speech.active:
                self._set_state(State.SPEAKING)
            await speech.finish()
            result.spoken = speech.spoken
            trace.mark("done")
            self._set_state(State.IDLE)
            self._trim_history()
        self._reporter.report(
            IntelligenceInfo.TurnCompleted,
            f"response_ms={trace.response_ms()} stages={trace.summary()}",
        )
        return result

    async def _stop_reflex(self, result: TurnResult, speech: SpeechQueue) -> None:
        """Stop first, without waiting on a model or a network."""
        result.reflex = True
        outcome = await self._tools.execute(ToolCall("reflex", STOP_TOOL, {}))
        result.tool_results.append(outcome)
        await self._sink.play_cue("stop")
        reply = prompts.REPLY_STOPPING if outcome.ok else prompts.REPLY_STOP_FAILED
        speech.say(reply)
        self.history += [UserMessage(result.heard), AssistantMessage(reply)]

    async def _converse(self, text: str, result: TurnResult, speech: SpeechQueue) -> None:
        self.history.append(UserMessage(text))
        for round_number in range(self._max_tool_rounds + 1):
            self._set_state(State.THINKING)
            splitter = SentenceSplitter()
            said: list[str] = []
            calls: list[ToolCall] = []
            try:
                stream = self._model.stream(self._system(), list(self.history), self._tools.specs())
                async for event in stream:
                    result.trace.mark("model_first_token")
                    if isinstance(event, TextDelta):
                        said.append(event.text)
                        for sentence in splitter.feed(event.text):
                            speech.say(sentence)
                    elif isinstance(event, ToolCallRequested):
                        calls.append(event.call)
            except Exception as err:
                self._reporter.report(IntelligenceError.ModelRequestFailed, error=err)
                result.error = f"model: {err}"
                speech.say(prompts.REPLY_MODEL_FAILED)
                self.history.append(AssistantMessage(prompts.REPLY_MODEL_FAILED))
                return
            remainder = splitter.flush()
            if remainder:
                speech.say(remainder)

            if not calls:
                self.history.append(AssistantMessage("".join(said)))
                return
            if round_number == self._max_tool_rounds:
                # Still asking for tools after the limit: stop here, run nothing more.
                result.error = "tool round limit reached"
                speech.say(prompts.REPLY_TOO_MANY_STEPS)
                self.history.append(AssistantMessage(prompts.REPLY_TOO_MANY_STEPS))
                return

            self.history.append(AssistantMessage("".join(said), tuple(calls)))
            # One at a time and in order: these can be physical actions.
            outcomes = await self._run_calls(calls)
            result.tool_results += outcomes
            self.history.append(ToolResultsMessage(tuple(outcomes)))

    async def _run_calls(self, calls: list[ToolCall]) -> list[ToolResult]:
        outcomes: list[ToolResult] = []
        for call in calls:
            stopped = any(o.data.get("safety_stop") for o in outcomes)
            if stopped and self._tools.moves(call.name):
                # "Go to the kitchen, then follow the dog": if the first went
                # wrong, do not set off on the second.
                error = "Not run: an earlier movement in this reply ended in a safety stop."
                outcomes.append(ToolResult(call.id, call.name, False, {"error": error}))
            else:
                outcomes.append(await self._tools.execute(call))
        return outcomes

    # -- Spoken requests ----------------------------------------------------- #

    async def listen_once(
        self,
        source: AudioSource,
        wake: WakeWordDetector,
        endpoint: EndpointDetector,
        stt: SpeechToText,
    ) -> TurnResult | None:
        """Wait for the wake word, record one request, and answer it.

        Returns None if the audio ended before a complete request was heard.
        """
        trace = TurnTrace(self._clock)
        recording: list[bytes] = []
        awake = False
        ended = False
        async for frame in source.frames():
            if not awake:
                if wake.detect(frame):
                    awake = True
                    trace.mark("wake")
                    endpoint.reset()
                    self._set_state(State.LISTENING)
                    await self._sink.play_cue("listening")
                continue
            recording.append(frame)
            if endpoint.speech_ended(frame):
                ended = True
                break
        if not ended:
            self._set_state(State.IDLE)
            return None

        trace.mark("speech_end")
        # An instant sound, so the wait for the reply never feels like silence.
        await self._sink.play_cue("heard")
        text = (await stt.transcribe(b"".join(recording))).strip()
        trace.mark("transcribed")
        if not text:
            self._set_state(State.IDLE)
            return None
        return await self.handle_text(text, trace)

    # -- Helpers --------------------------------------------------------------- #

    def _system(self) -> str:
        if self._context is None:
            return self._system_prompt
        extra = self._context().strip()
        return f"{self._system_prompt}\n\n{extra}" if extra else self._system_prompt

    def _set_state(self, state: State) -> None:
        if state is self.state:
            return
        self.state = state
        if self._on_state:
            self._on_state(state)

    def _trim_history(self) -> None:
        """Keep the last few turns. Cuts only at a user message, so a tool call
        is never separated from its result."""
        starts = [i for i, m in enumerate(self.history) if isinstance(m, UserMessage)]
        if len(starts) > self._max_history_turns:
            del self.history[: starts[-self._max_history_turns]]

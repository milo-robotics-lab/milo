"""Speak sentences in order, in the background.

The orchestrator hands over each sentence the moment the model finishes it and
goes straight back to reading the model's stream. That overlap is what lets
MILO start talking before the full reply exists.
"""

from __future__ import annotations

import asyncio

from .intelligence_log import IntelligenceError, SafeReporter
from .interfaces import AudioSink, TextToSpeech
from .latency import TurnTrace


class SpeechQueue:
    def __init__(
        self, tts: TextToSpeech, sink: AudioSink, trace: TurnTrace, reporter: SafeReporter
    ) -> None:
        self._reporter = reporter
        self._tts = tts
        self._sink = sink
        self._trace = trace
        self._queue: asyncio.Queue[str | None] = asyncio.Queue()
        self._task: asyncio.Task[None] | None = None
        self.spoken: list[str] = []

    @property
    def active(self) -> bool:
        """True once anything has been queued and until finish() returns."""
        return self._task is not None

    def say(self, sentence: str) -> None:
        if self._task is None:
            self._task = asyncio.create_task(self._run())
        self._trace.mark("first_sentence")
        self._queue.put_nowait(sentence)

    async def finish(self) -> None:
        """Wait until everything queued has been spoken."""
        if self._task is None:
            return
        self._queue.put_nowait(None)
        await self._task
        self._task = None

    async def _run(self) -> None:
        while True:
            sentence = await self._queue.get()
            if sentence is None:
                return
            try:
                audio = await self._tts.synthesize(sentence)
                self._trace.mark("first_audio")
                await self._sink.play(audio)
                self.spoken.append(sentence)
            except Exception as err:  # one bad sentence must not silence the rest
                self._reporter.report(IntelligenceError.SpeechFailed, repr(sentence), err)

"""Stand-ins for every stage, so the whole pipeline runs with no hardware,
no models and no network. Used by the tests and for development on a laptop."""

from __future__ import annotations

from typing import Any, AsyncIterator, Sequence

from .events import Message, ModelEvent


class FakeAudioSource:
    def __init__(self, frames: Sequence[bytes]) -> None:
        self._frames = list(frames)

    async def frames(self) -> AsyncIterator[bytes]:
        for frame in self._frames:
            yield frame


class FakeWakeWord:
    """Fires on one exact frame."""

    def __init__(self, trigger: bytes = b"WAKE") -> None:
        self._trigger = trigger

    def detect(self, frame: bytes) -> bool:
        return frame == self._trigger


class FakeEndpoint:
    """Reports the end of speech on one exact frame."""

    def __init__(self, marker: bytes = b"END") -> None:
        self._marker = marker
        self.resets = 0

    def reset(self) -> None:
        self.resets += 1

    def speech_ended(self, frame: bytes) -> bool:
        return frame == self._marker


class FakeSpeechToText:
    def __init__(self, text: str) -> None:
        self._text = text
        self.received: list[bytes] = []

    async def transcribe(self, audio: bytes) -> str:
        self.received.append(audio)
        return self._text


class ScriptedModel:
    """Replays prepared answers, one list of events per request.

    Put an exception in the script to make that request fail. Every request is
    recorded in `requests` so tests can check exactly what the model was shown.
    """

    def __init__(self, script: Sequence[Sequence[ModelEvent] | Exception]) -> None:
        self._script = list(script)
        self.requests: list[dict[str, Any]] = []

    async def stream(
        self,
        system: str,
        messages: Sequence[Message],
        tools: Sequence[dict[str, Any]],
    ) -> AsyncIterator[ModelEvent]:
        self.requests.append({"system": system, "messages": list(messages), "tools": list(tools)})
        if len(self.requests) > len(self._script):
            raise AssertionError("ScriptedModel was asked for more answers than scripted")
        answer = self._script[len(self.requests) - 1]
        if isinstance(answer, Exception):
            raise answer
        for event in answer:
            yield event


class FakeTextToSpeech:
    """'Audio' is just the sentence as bytes, so tests can read what was spoken."""

    def __init__(self) -> None:
        self.sentences: list[str] = []

    async def synthesize(self, text: str) -> bytes:
        self.sentences.append(text)
        return text.encode()


class RecordingSink:
    def __init__(self) -> None:
        self.events: list[tuple[str, Any]] = []  # ("cue", name) and ("audio", bytes), in order

    async def play(self, audio: bytes) -> None:
        self.events.append(("audio", audio))

    async def play_cue(self, name: str) -> None:
        self.events.append(("cue", name))

    @property
    def cues(self) -> list[str]:
        return [value for kind, value in self.events if kind == "cue"]

    @property
    def audio(self) -> list[bytes]:
        return [value for kind, value in self.events if kind == "audio"]

"""The seams of the voice pipeline.

Every stage is an interface so a real model, a cloud service or a test fake can
be swapped in without touching the orchestrator. Fakes live in fakes.py.

Audio is 16 kHz, mono, 16-bit PCM throughout, in 80 ms frames.
"""

from __future__ import annotations

from typing import Any, AsyncIterator, Protocol, Sequence

from .events import Message, ModelEvent

SAMPLE_RATE_HZ = 16_000
FRAME_MS = 80
FRAME_BYTES = SAMPLE_RATE_HZ * FRAME_MS // 1000 * 2


class AudioSource(Protocol):
    """A microphone, or a recording standing in for one."""

    def frames(self) -> AsyncIterator[bytes]: ...


class WakeWordDetector(Protocol):
    """Always listening. Returns True on the frame that completes "Hey MILO"."""

    def detect(self, frame: bytes) -> bool: ...


class EndpointDetector(Protocol):
    """Decides when the person has finished speaking."""

    def reset(self) -> None: ...

    def speech_ended(self, frame: bytes) -> bool: ...


class SpeechToText(Protocol):
    async def transcribe(self, audio: bytes) -> str: ...


class LanguageModel(Protocol):
    """A model that streams text and tool calls. It is given tool specs, never tools."""

    def stream(
        self,
        system: str,
        messages: Sequence[Message],
        tools: Sequence[dict[str, Any]],
    ) -> AsyncIterator[ModelEvent]: ...


class TextToSpeech(Protocol):
    async def synthesize(self, text: str) -> bytes: ...


class AudioSink(Protocol):
    """A speaker."""

    async def play(self, audio: bytes) -> None: ...

    async def play_cue(self, name: str) -> None:
        """Play a short stored sound by name, such as "heard" or "stop"."""
        ...

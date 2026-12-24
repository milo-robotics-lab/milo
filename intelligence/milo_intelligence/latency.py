"""Timestamps for one conversation turn, so slow stages are measured, not guessed."""

from __future__ import annotations

import time
from typing import Callable

# The stages a spoken turn passes through, in order.
STAGES = (
    "wake",  # wake word heard
    "speech_end",  # the person stopped talking
    "transcribed",  # speech-to-text finished
    "start",  # text handed to the orchestrator
    "model_first_token",  # the model began answering
    "first_sentence",  # first full sentence ready to speak
    "first_audio",  # first sound out of the speaker
    "done",
)


class TurnTrace:
    def __init__(self, clock: Callable[[], float] = time.monotonic) -> None:
        self._clock = clock
        self.marks: dict[str, float] = {}

    def mark(self, stage: str) -> None:
        """Record the first time a stage is reached. Later calls are ignored."""
        self.marks.setdefault(stage, self._clock())

    def ms_between(self, earlier: str, later: str) -> float | None:
        if earlier not in self.marks or later not in self.marks:
            return None
        return round((self.marks[later] - self.marks[earlier]) * 1000, 1)

    def summary(self) -> dict[str, float]:
        """Milliseconds from the first recorded stage to each later one.

        The figure to watch is speech_end -> first_audio: how long the person
        waits in silence. See response_ms().
        """
        if not self.marks:
            return {}
        origin = min(self.marks.values())
        ordered = sorted(self.marks.items(), key=lambda item: item[1])
        return {stage: round((at - origin) * 1000, 1) for stage, at in ordered}

    def response_ms(self) -> float | None:
        """Silence the person sits through: end of their speech to MILO's first sound."""
        start = "speech_end" if "speech_end" in self.marks else "start"
        return self.ms_between(start, "first_audio")

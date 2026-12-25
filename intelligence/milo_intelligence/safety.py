"""The stop reflex.

"MILO, stop" must work even when the network or the model is slow or down, so
it does not go through the model at all. The orchestrator checks every
transcript here first and, on a match, runs the stop tool directly.

Only a whole utterance that is nothing but a stop command matches. "Stop the
music" is a request about a device and goes to the model as usual.
"""

from __future__ import annotations

import re

_FILLER = {"hey", "milo", "please", "now", "right", "ok", "okay"}
_STOP_PHRASES = {
    "stop",
    "stop moving",
    "stop it",
    "stop there",
    "halt",
    "freeze",
    "stay",
    "stay there",
}


def is_stop_command(text: str) -> bool:
    words = [w for w in re.findall(r"[a-z']+", text.lower()) if w not in _FILLER]
    return " ".join(words) in _STOP_PHRASES

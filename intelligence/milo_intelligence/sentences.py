"""Cut a streaming reply into sentences, so speech can start before the reply ends."""

from __future__ import annotations

import re

# Sentence punctuation followed by whitespace. "3.5" and "e.g" mid-word do not split.
_BOUNDARY = re.compile(r"[.!?]+[\"')\]]*\s+|\n+")


class SentenceSplitter:
    def __init__(self) -> None:
        self._buffer = ""

    def feed(self, text: str) -> list[str]:
        """Add streamed text. Returns the sentences it completed, in order."""
        self._buffer += text
        sentences = []
        while True:
            match = _BOUNDARY.search(self._buffer)
            if match is None:
                break
            sentence = self._buffer[: match.end()].strip()
            self._buffer = self._buffer[match.end() :]
            if sentence:
                sentences.append(sentence)
        return sentences

    def flush(self) -> str | None:
        """The unfinished remainder, once the reply has ended."""
        rest, self._buffer = self._buffer.strip(), ""
        return rest or None

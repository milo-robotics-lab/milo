"""The data that moves between the parts of the intelligence process."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Any, Union


@dataclass(frozen=True)
class ToolCall:
    """The model asking for one tool to be run. This is all a model can ever do."""

    id: str
    name: str
    arguments: dict[str, Any]


@dataclass(frozen=True)
class ToolResult:
    """What a tool reported back. `data` holds {"error": "..."} when ok is False."""

    call_id: str
    name: str
    ok: bool
    data: dict[str, Any]


# -- What a model emits while it answers ----------------------------------- #


@dataclass(frozen=True)
class TextDelta:
    """The next piece of the spoken reply."""

    text: str


@dataclass(frozen=True)
class ToolCallRequested:
    call: ToolCall


ModelEvent = Union[TextDelta, ToolCallRequested]


# -- Conversation history ---------------------------------------------------- #


@dataclass(frozen=True)
class UserMessage:
    text: str


@dataclass(frozen=True)
class AssistantMessage:
    text: str
    tool_calls: tuple[ToolCall, ...] = ()


@dataclass(frozen=True)
class ToolResultsMessage:
    results: tuple[ToolResult, ...]


Message = Union[UserMessage, AssistantMessage, ToolResultsMessage]

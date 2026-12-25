"""The only door between the language model and the rest of MILO.

The model never touches anything directly. It can only name a tool registered
here and supply arguments. The registry then decides what happens:

  1. the tool must exist
  2. the arguments must match the tool's declared schema
  3. the handler runs under a time limit

A failure at any step is returned to the model as an error result, so it can
correct itself, and nothing else is touched. execute() never raises.
"""

from __future__ import annotations

import asyncio
import logging
import re
from dataclasses import dataclass
from typing import Any, Awaitable, Callable

from ..events import ToolCall, ToolResult
from .validation import validate

log = logging.getLogger("milo.intelligence.tools")

# read:   looks something up, changes nothing
# home:   changes a smart-home device through Home Assistant
# motion: makes the robot physically move
KINDS = ("read", "home", "motion")
_NAME = re.compile(r"^[a-z][a-z0-9_]{1,63}$")

Handler = Callable[[dict[str, Any]], Awaitable[dict[str, Any]]]


@dataclass(frozen=True)
class Tool:
    name: str
    description: str
    parameters: dict[str, Any]
    handler: Handler
    kind: str = "read"
    timeout_s: float = 10.0


class ToolRegistry:
    def __init__(self) -> None:
        self._tools: dict[str, Tool] = {}

    def register(self, tool: Tool) -> None:
        if not _NAME.match(tool.name):
            raise ValueError(f"Tool name '{tool.name}' must be lower_snake_case")
        if tool.name in self._tools:
            raise ValueError(f"Tool '{tool.name}' is already registered")
        if tool.kind not in KINDS:
            raise ValueError(f"Tool '{tool.name}' has unknown kind '{tool.kind}'")
        if tool.parameters.get("type") != "object":
            raise ValueError(f"Tool '{tool.name}' parameters must be an object schema")
        if tool.timeout_s <= 0:
            raise ValueError(f"Tool '{tool.name}' needs a positive timeout")
        self._tools[tool.name] = tool

    def names(self) -> list[str]:
        return list(self._tools)

    def kind_of(self, name: str) -> str | None:
        tool = self._tools.get(name)
        return tool.kind if tool else None

    def specs(self) -> list[dict[str, Any]]:
        """What the model is shown: names, descriptions and schemas. Never handlers."""
        return [
            {"name": t.name, "description": t.description, "parameters": t.parameters}
            for t in self._tools.values()
        ]

    async def execute(self, call: ToolCall) -> ToolResult:
        def failed(message: str) -> ToolResult:
            return ToolResult(call.id, call.name, False, {"error": message})

        tool = self._tools.get(call.name)
        if tool is None:
            available = ", ".join(self._tools) or "none"
            return failed(f"Unknown tool '{call.name}'. Available tools: {available}.")

        if not isinstance(call.arguments, dict):
            return failed("Arguments must be an object.")
        problems = validate(tool.parameters, call.arguments)
        if problems:
            return failed("Invalid arguments: " + "; ".join(problems))

        try:
            data = await asyncio.wait_for(tool.handler(dict(call.arguments)), tool.timeout_s)
        except asyncio.TimeoutError:
            return failed(f"'{call.name}' did not finish within {tool.timeout_s:g} seconds.")
        except Exception as err:  # a broken tool must not take the conversation down
            log.exception("Tool %s failed", call.name)
            return failed(f"'{call.name}' failed: {err}")

        if not isinstance(data, dict):
            data = {"result": data}
        return ToolResult(call.id, call.name, bool(data.get("ok", True)), data)

"""The only door between the language model and the rest of MILO.

The model never touches anything directly. It can only name a tool registered
here and supply arguments. The registry then decides what happens:

  1. the tool must exist
  2. the arguments must match the tool's declared schema
  3. the handler runs under a time limit

A failure at any step is returned to the model as an error result, so it can
correct itself.

Movement gets more care, because the robot can carry on after we stop waiting:

  * A motion tool that times out, fails or is cancelled is followed by a stop.
  * A stop that the robot does not confirm turns on Emergency Stop.
  * While Emergency Stop is active every motion tool is refused, except stopping.
  * Only a person can release it. There is no tool for that.

This is the first line of defence, not the only one. The robot has to enforce
the same rules itself; see RobotLink in motion.py.
"""

from __future__ import annotations

import asyncio
import re
from dataclasses import dataclass
from typing import Any, Awaitable, Callable

from ..events import ToolCall, ToolResult
from ..intelligence_log import (
    IntelligenceCritical,
    IntelligenceError,
    IntelligenceInfo,
    IntelligenceWarning,
    LoggerManager,
    SafeReporter,
)
from .validation import validate

# read:   looks something up, changes nothing
# home:   changes a smart-home device through Home Assistant
# motion: makes the robot physically move
KINDS = ("read", "home", "motion")
_NAME = re.compile(r"^[a-z][a-z0-9_]{1,63}$")

Handler = Callable[[dict[str, Any]], Awaitable[dict[str, Any]]]
SafeStop = Callable[[], Awaitable[dict[str, Any]]]

STOP_TIMEOUT_S = 1.0
STOP_ATTEMPTS = 2


@dataclass(frozen=True)
class Tool:
    name: str
    description: str
    parameters: dict[str, Any]
    handler: Handler
    kind: str = "read"
    timeout_s: float = 10.0
    # How to stop what this tool starts. Every motion tool must have one.
    safe_stop: SafeStop | None = None
    # True only for the stop tool itself: it runs safe_stop, even in an emergency.
    stops_motion: bool = False


class ToolRegistry:
    def __init__(self, logger: LoggerManager | None = None) -> None:
        self._reporter = SafeReporter(logger)
        self._tools: dict[str, Tool] = {}
        self._emergency: str | None = None
        self._moving: set[asyncio.Future[Any]] = set()  # motion calls in progress
        self._stops = 0  # stops so far, to notice one arriving during a motion call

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
        if (tool.kind == "motion" or tool.stops_motion) and tool.safe_stop is None:
            raise ValueError(f"Tool '{tool.name}' moves MILO, so it needs a safe_stop")
        self._tools[tool.name] = tool

    def names(self) -> list[str]:
        return list(self._tools)

    def kind_of(self, name: str) -> str | None:
        tool = self._tools.get(name)
        return tool.kind if tool else None

    def moves(self, name: str) -> bool:
        """Whether this tool can set MILO moving. Stopping does not count."""
        tool = self._tools.get(name)
        return tool is not None and tool.kind == "motion" and not tool.stops_motion

    def specs(self) -> list[dict[str, Any]]:
        """What the model is shown: names, descriptions and schemas. Never handlers."""
        return [
            {"name": t.name, "description": t.description, "parameters": t.parameters}
            for t in self._tools.values()
        ]

    # -- Emergency stop ------------------------------------------------------ #

    @property
    def emergency(self) -> str | None:
        """Why Emergency Stop is active, or None if it is not."""
        return self._emergency

    async def emergency_stop(self, reason: str) -> bool:
        """Refuse all movement from now on, and stop the robot.

        Returns whether the robot confirmed that it stopped. Stays in force
        either way until a person releases it.
        """
        self._emergency = reason
        self._reporter.report(IntelligenceCritical.EmergencyStopActivated, reason)
        stops = {t.safe_stop for t in self._tools.values() if t.safe_stop is not None}
        confirmed = [(await self._halt(stop))[0] for stop in stops]
        return all(confirmed)

    def release_emergency_stop(self) -> None:
        """For a person to use, such as "Restart MILO" in the app. Never
        register this as a tool: the model must not be able to release it."""
        if self._emergency is not None:
            self._reporter.report(IntelligenceInfo.EmergencyStopReleased, f"was: {self._emergency}")
        self._emergency = None

    # -- Running a call ------------------------------------------------------ #

    async def execute(self, call: ToolCall) -> ToolResult:
        def failed(message: str, **extra: Any) -> ToolResult:
            return ToolResult(call.id, call.name, False, {"error": message, **extra})

        tool = self._tools.get(call.name)
        if tool is None:
            available = ", ".join(self._tools) or "none"
            return failed(f"Unknown tool '{call.name}'. Available tools: {available}.")

        if tool.stops_motion:
            # Before the argument check: a badly worded stop is still a stop.
            assert tool.safe_stop is not None
            confirmed, data = await self._halt(tool.safe_stop)
            return ToolResult(call.id, call.name, confirmed, data)

        if not isinstance(call.arguments, dict):
            return failed("Arguments must be an object.")
        problems = validate(tool.parameters, call.arguments)
        if problems:
            return failed("Invalid arguments: " + "; ".join(problems))

        moves = tool.kind == "motion"
        if moves and self._emergency is not None:
            self._reporter.report(IntelligenceWarning.MotionRefused, call.name)
            return failed(
                f"Emergency Stop is active: {self._emergency} MILO will not move until a "
                "person releases it. You cannot release it.",
                emergency_stop=True,
            )

        stops_before = self._stops
        task = asyncio.ensure_future(tool.handler(dict(call.arguments)))
        if moves:
            self._moving.add(task)
        try:
            # Not wait_for: that waits for the handler to finish cancelling, so a
            # stuck one could hold up the stop below.
            await asyncio.wait({task}, timeout=tool.timeout_s)
        except asyncio.CancelledError:
            _abandon(task)
            if moves:
                await asyncio.shield(self._halt(tool.safe_stop))
            raise
        finally:
            self._moving.discard(task)

        problem = None
        if not task.done():
            _abandon(task)
            problem = f"'{call.name}' did not finish within {tool.timeout_s:g} seconds."
            self._reporter.report(
                IntelligenceWarning.ToolTimedOut, f"{call.name} after {tool.timeout_s:g} s"
            )
        elif task.cancelled():
            problem = f"'{call.name}' was interrupted by a stop."
            self._reporter.report(IntelligenceWarning.MotionInterrupted, call.name)
        elif task.exception() is not None:
            # A broken tool must not take the conversation down.
            self._reporter.report(IntelligenceError.ToolFailed, call.name, task.exception())
            problem = f"'{call.name}' failed: {task.exception()}"
        elif moves and self._stops != stops_before:
            problem = f"'{call.name}' was overtaken by a stop."
            self._reporter.report(IntelligenceWarning.MotionInterrupted, call.name)

        if problem is None:
            data = task.result()
            if not isinstance(data, dict):
                data = {"result": data}
            return ToolResult(call.id, call.name, bool(data.get("ok", True)), data)

        if moves:
            # We stopped waiting, but the robot may already have the goal and be
            # carrying it out. Take it back.
            confirmed, _ = await self._halt(tool.safe_stop)
            outcome = (
                "MILO was told to stop, and confirmed it."
                if confirmed
                else "MILO was told to stop but did not confirm it, so Emergency Stop is now active."
            )
            return failed(f"{problem} {outcome}", safety_stop=True, stop_confirmed=confirmed)
        if tool.kind == "home":
            problem += " It may still have taken effect, so check before saying it did not."
        return failed(problem)

    async def _halt(self, stop: SafeStop) -> tuple[bool, dict[str, Any]]:
        """Stop the robot. If it does not confirm, latch Emergency Stop."""
        self._stops += 1
        for task in self._moving:
            task.cancel()
        problem = ""
        for _ in range(STOP_ATTEMPTS):
            task = asyncio.ensure_future(stop())
            try:
                await asyncio.wait({task}, timeout=STOP_TIMEOUT_S)
            except asyncio.CancelledError:
                # Let the stop itself go through, whatever happened to us.
                task.add_done_callback(_ignore_result)
                raise
            if not task.done():
                _abandon(task)
                problem = f"no answer within {STOP_TIMEOUT_S:g} seconds"
            elif task.cancelled():
                problem = "the stop was cancelled"
            elif task.exception() is not None:
                problem = str(task.exception())
            else:
                data = task.result()
                # Only a plain "ok" counts. Anything vaguer is not a stop.
                if isinstance(data, dict) and data.get("ok") is True:
                    return True, data
                problem = f"the robot answered {data}"
        self._reporter.report(IntelligenceCritical.StopNotConfirmed, problem)
        if self._emergency is None:
            self._emergency = "MILO did not confirm that it stopped."
            self._reporter.report(IntelligenceCritical.EmergencyStopActivated, self._emergency)
        return False, {
            "ok": False,
            "error": f"The stop was not confirmed: {problem}.",
            "emergency_stop": True,
        }


def _ignore_result(task: asyncio.Future[Any]) -> None:
    if not task.cancelled():
        task.exception()


def _abandon(task: asyncio.Future[Any]) -> None:
    """Cancel without waiting, and without a warning if it fails later."""
    task.add_done_callback(_ignore_result)
    task.cancel()

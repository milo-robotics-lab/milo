"""Tools that make MILO move.

The model asks for goals ("go to the kitchen"), never for wheel speeds. A goal
is handed to a RobotLink, which will become the bridge to MILO's C++ bus. On the
robot, navigation turns goals into DriveCommand messages on drive/autonomous,
manual driving from the app overrides them in DriveCommandArbiter, and the
200 ms drive watchdog stops the wheels if commands stop arriving. Those
protections live below this layer and the model cannot reach around them.

The watchdog does not cover everything. While navigation is still working on a
goal it keeps sending fresh commands, so a goal we have given up on has to be
taken back with a stop. ToolRegistry does that; RobotLink lists what the robot
must do for itself.

StubRobotLink stands in until the bridge exists. It records goals and moves nothing.
"""

from __future__ import annotations

import itertools
from dataclasses import dataclass, field
from typing import Any, Protocol

from .registry import Tool, ToolRegistry

STOP_TOOL = "stop"


@dataclass(frozen=True)
class RobotGoal:
    kind: str
    params: dict[str, Any] = field(default_factory=dict)
    # Increases with every goal and stop, so the robot can tell which came first.
    sequence: int = 0


class RobotLink(Protocol):
    """The way to the robot. Whatever is on the other end must, by itself and
    whatever this process does:

    1. Refuse every goal except "stop" while Emergency Stop is active, with
       {"ok": False, "emergency_stop": True}. The app and the C++ side can turn it
       on without this process knowing.
    2. Drop a goal whose sequence is lower than that of a stop it has seen. A goal
       delayed on the way must not restart a robot that was told to stop.
    3. Answer "stop" with {"ok": True} only once the current goal is cancelled.
    4. Stop if this process goes silent while a goal of its is running.

    StubRobotLink does 1 to 3, so tests run against the same rules.
    """

    async def send_goal(self, goal: RobotGoal) -> dict[str, Any]: ...

    async def status(self) -> dict[str, Any]: ...


class StubRobotLink:
    """Records goals and reports them as simulated. Nothing moves."""

    def __init__(self) -> None:
        self.goals: list[RobotGoal] = []
        self.emergency_stop = False
        self._last_stop = -1

    async def send_goal(self, goal: RobotGoal) -> dict[str, Any]:
        if goal.kind == STOP_TOOL:
            self._last_stop = max(self._last_stop, goal.sequence)
        elif self.emergency_stop:
            return {"ok": False, "emergency_stop": True, "error": "Emergency Stop is active."}
        elif goal.sequence < self._last_stop:
            return {"ok": False, "error": "MILO was told to stop after this goal was sent."}
        self.goals.append(goal)
        return {
            "ok": True,
            "simulated": True,
            "note": "No robot is connected. The goal was recorded but nothing moved.",
        }

    async def status(self) -> dict[str, Any]:
        last = self.goals[-1].kind if self.goals else None
        return {
            "ok": True,
            "simulated": True,
            "connected": False,
            "last_goal": last,
            "emergency_stop": self.emergency_stop,
        }


def register_motion_tools(registry: ToolRegistry, link: RobotLink) -> None:
    sequence = itertools.count(1)

    def goal(kind: str):
        async def handler(arguments: dict[str, Any]) -> dict[str, Any]:
            return await link.send_goal(RobotGoal(kind, arguments, next(sequence)))

        return handler

    async def safe_stop() -> dict[str, Any]:
        return await link.send_goal(RobotGoal(STOP_TOOL, {}, next(sequence)))

    async def status(_: dict[str, Any]) -> dict[str, Any]:
        data = dict(await link.status())
        if registry.emergency is not None:
            data.update(emergency_stop=True, emergency_reason=registry.emergency)
        return data

    no_arguments = {"type": "object", "properties": {}}

    registry.register(
        Tool(
            name="go_to_room",
            description=(
                "Drive MILO to a room in the home, such as 'Kitchen'. Use when asked to go "
                "somewhere, or before acting on something in another room."
            ),
            parameters={
                "type": "object",
                "properties": {"room": {"type": "string", "description": "Room name."}},
                "required": ["room"],
            },
            handler=goal("go_to_room"),
            kind="motion",
            timeout_s=5.0,
            safe_stop=safe_stop,
        )
    )
    registry.register(
        Tool(
            name="come_here",
            description="Drive MILO to the person who is speaking.",
            parameters=no_arguments,
            handler=goal("come_here"),
            kind="motion",
            timeout_s=5.0,
            safe_stop=safe_stop,
        )
    )
    registry.register(
        Tool(
            name="follow",
            description=(
                "Follow a person or animal MILO can see, such as 'the dog', until told to stop."
            ),
            parameters={
                "type": "object",
                "properties": {
                    "target": {"type": "string", "description": "Who or what to follow."}
                },
                "required": ["target"],
            },
            handler=goal("follow"),
            kind="motion",
            timeout_s=5.0,
            safe_stop=safe_stop,
        )
    )
    registry.register(
        Tool(
            name=STOP_TOOL,
            description="Stop moving immediately and cancel the current goal.",
            parameters=no_arguments,
            handler=goal(STOP_TOOL),
            kind="motion",
            safe_stop=safe_stop,
            stops_motion=True,
        )
    )
    registry.register(
        Tool(
            name="get_robot_status",
            description="Report whether MILO is connected, moving, in Emergency Stop, and what it is doing.",
            parameters=no_arguments,
            handler=status,
            kind="read",
            timeout_s=2.0,
        )
    )

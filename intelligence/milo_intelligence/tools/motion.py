"""Tools that make MILO move.

The model asks for goals ("go to the kitchen"), never for wheel speeds. A goal
is handed to a RobotLink, which will become the bridge to MILO's C++ bus. On the
robot, navigation turns goals into DriveCommand messages on drive/autonomous,
manual driving from the app overrides them in DriveCommandArbiter, and the
200 ms drive watchdog stops the wheels if commands stop arriving. Those
protections live below this layer and the model cannot reach around them.

StubRobotLink stands in until the bridge exists. It records goals and moves nothing.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any, Protocol

from .registry import Tool, ToolRegistry

STOP_TOOL = "stop"


@dataclass(frozen=True)
class RobotGoal:
    kind: str
    params: dict[str, Any] = field(default_factory=dict)


class RobotLink(Protocol):
    async def send_goal(self, goal: RobotGoal) -> dict[str, Any]: ...

    async def status(self) -> dict[str, Any]: ...


class StubRobotLink:
    """Records goals and reports them as simulated. Nothing moves."""

    def __init__(self) -> None:
        self.goals: list[RobotGoal] = []

    async def send_goal(self, goal: RobotGoal) -> dict[str, Any]:
        self.goals.append(goal)
        return {
            "ok": True,
            "simulated": True,
            "note": "No robot is connected. The goal was recorded but nothing moved.",
        }

    async def status(self) -> dict[str, Any]:
        last = self.goals[-1].kind if self.goals else None
        return {"ok": True, "simulated": True, "connected": False, "last_goal": last}


def register_motion_tools(registry: ToolRegistry, link: RobotLink) -> None:
    def goal(kind: str):
        async def handler(arguments: dict[str, Any]) -> dict[str, Any]:
            return await link.send_goal(RobotGoal(kind, arguments))

        return handler

    async def status(_: dict[str, Any]) -> dict[str, Any]:
        return await link.status()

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
        )
    )
    registry.register(
        Tool(
            name=STOP_TOOL,
            description="Stop moving immediately and cancel the current goal.",
            parameters=no_arguments,
            handler=goal("stop"),
            kind="motion",
            timeout_s=2.0,
        )
    )
    registry.register(
        Tool(
            name="get_robot_status",
            description="Report whether MILO is connected, moving, and what it is doing.",
            parameters=no_arguments,
            handler=status,
            kind="read",
            timeout_s=2.0,
        )
    )

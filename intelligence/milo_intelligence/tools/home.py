"""Smart-home tools, delegated to the Home Assistant package.

The tool definitions and the code that runs them already exist in milo_ha
(list_devices and control_devices). This module only registers them, so there
is one source of truth. Wiring, once milo_ha is in the repository:

    import milo_ha
    register_home_tools(
        registry,
        specs=milo_ha.TOOLS,
        run=lambda name, arguments: milo_ha.run_tool(devices, name, arguments),
    )
"""

from __future__ import annotations

from typing import Any, Awaitable, Callable, Sequence

from .registry import Tool, ToolRegistry

RunHomeTool = Callable[[str, dict[str, Any]], Awaitable[dict[str, Any]]]


def register_home_tools(
    registry: ToolRegistry,
    specs: Sequence[dict[str, Any]],
    run: RunHomeTool,
    timeout_s: float = 10.0,
) -> None:
    for spec in specs:
        name = spec["name"]

        def handler(arguments: dict[str, Any], _name: str = name) -> Awaitable[dict[str, Any]]:
            return run(_name, arguments)

        # Reading the home is "read"; anything that changes a device is "home".
        kind = "read" if name.startswith(("list_", "get_")) else "home"
        registry.register(
            Tool(
                name=name,
                description=spec["description"],
                parameters=spec["parameters"],
                handler=handler,
                kind=kind,
                timeout_s=timeout_s,
            )
        )

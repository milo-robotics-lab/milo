import asyncio
import unittest

from milo_intelligence.events import ToolCall
from milo_intelligence.tools import (
    StubRobotLink,
    Tool,
    ToolRegistry,
    register_home_tools,
    register_motion_tools,
    validate,
)

ROOM_SCHEMA = {
    "type": "object",
    "properties": {
        "room": {"type": "string"},
        "level": {"type": "number", "minimum": 0, "maximum": 100},
        "kind": {"type": "string", "enum": ["light", "fan"]},
        "ids": {"type": "array", "items": {"type": "string"}},
    },
    "required": ["room"],
}


class ValidationTest(unittest.TestCase):
    def test_accepts_matching_arguments(self):
        self.assertEqual(validate(ROOM_SCHEMA, {"room": "Kitchen", "level": 30, "ids": ["a"]}), [])

    def test_reports_missing_required(self):
        self.assertIn("missing required 'room'", validate(ROOM_SCHEMA, {})[0])

    def test_rejects_wrong_type(self):
        self.assertIn("expected string", validate(ROOM_SCHEMA, {"room": 7})[0])

    def test_rejects_value_outside_enum_and_range(self):
        errors = validate(ROOM_SCHEMA, {"room": "x", "kind": "lock", "level": 140})
        self.assertEqual(len(errors), 2)

    def test_rejects_undeclared_argument(self):
        self.assertIn("unknown argument 'speed'", validate(ROOM_SCHEMA, {"room": "x", "speed": 9})[0])

    def test_boolean_is_not_a_number(self):
        self.assertIn("expected number", validate(ROOM_SCHEMA, {"room": "x", "level": True})[0])

    def test_checks_array_items(self):
        self.assertIn("ids[1]", validate(ROOM_SCHEMA, {"room": "x", "ids": ["a", 2]})[0])


class RegistryTest(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.calls = []

        async def record(arguments):
            self.calls.append(arguments)
            return {"ok": True, "echo": arguments}

        self.registry = ToolRegistry()
        self.registry.register(Tool("set_room", "Sets a room.", ROOM_SCHEMA, record, kind="home"))

    async def test_runs_a_valid_call(self):
        result = await self.registry.execute(ToolCall("1", "set_room", {"room": "Kitchen"}))
        self.assertTrue(result.ok)
        self.assertEqual(self.calls, [{"room": "Kitchen"}])

    async def test_unknown_tool_is_an_error_naming_the_real_ones(self):
        result = await self.registry.execute(ToolCall("1", "open_door", {}))
        self.assertFalse(result.ok)
        self.assertIn("set_room", result.data["error"])

    async def test_invalid_arguments_never_reach_the_handler(self):
        result = await self.registry.execute(ToolCall("1", "set_room", {"room": "x", "speed": 9}))
        self.assertFalse(result.ok)
        self.assertEqual(self.calls, [])

    async def test_non_object_arguments_are_refused(self):
        result = await self.registry.execute(ToolCall("1", "set_room", "Kitchen"))
        self.assertFalse(result.ok)
        self.assertEqual(self.calls, [])

    async def test_handler_exception_becomes_an_error_result(self):
        async def broken(_):
            raise RuntimeError("wire fell out")

        self.registry.register(Tool("broken_tool", "Breaks.", {"type": "object"}, broken))
        with self.assertLogs("milo.intelligence.tools", level="ERROR"):
            result = await self.registry.execute(ToolCall("1", "broken_tool", {}))
        self.assertFalse(result.ok)
        self.assertIn("wire fell out", result.data["error"])

    async def test_slow_handler_times_out(self):
        async def slow(_):
            await asyncio.sleep(5)
            return {"ok": True}

        self.registry.register(Tool("slow_tool", "Slow.", {"type": "object"}, slow, timeout_s=0.05))
        result = await self.registry.execute(ToolCall("1", "slow_tool", {}))
        self.assertFalse(result.ok)
        self.assertIn("did not finish", result.data["error"])

    async def test_handler_reporting_failure_is_not_ok(self):
        async def refuses(_):
            return {"ok": False, "error": "No such device"}

        self.registry.register(Tool("refuses", "Refuses.", {"type": "object"}, refuses))
        self.assertFalse((await self.registry.execute(ToolCall("1", "refuses", {}))).ok)

    def test_specs_show_schemas_but_never_handlers(self):
        self.assertEqual(
            self.registry.specs(),
            [{"name": "set_room", "description": "Sets a room.", "parameters": ROOM_SCHEMA}],
        )

    def test_rejects_bad_registrations(self):
        async def noop(_):
            return {}

        bad = [
            Tool("set_room", "Duplicate.", {"type": "object"}, noop),
            Tool("SetRoom", "Bad name.", {"type": "object"}, noop),
            Tool("new_tool", "Bad kind.", {"type": "object"}, noop, kind="admin"),
            Tool("new_tool", "Bad schema.", {"type": "string"}, noop),
            Tool("new_tool", "Bad timeout.", {"type": "object"}, noop, timeout_s=0),
        ]
        for tool in bad:
            with self.assertRaises(ValueError, msg=tool.description):
                self.registry.register(tool)


class MotionToolsTest(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.link = StubRobotLink()
        self.registry = ToolRegistry()
        register_motion_tools(self.registry, self.link)

    def test_registers_goal_level_tools_only(self):
        self.assertEqual(
            self.registry.names(),
            ["go_to_room", "come_here", "follow", "stop", "get_robot_status"],
        )
        self.assertEqual(self.registry.kind_of("go_to_room"), "motion")
        self.assertEqual(self.registry.kind_of("get_robot_status"), "read")

    async def test_go_to_room_sends_one_goal(self):
        result = await self.registry.execute(ToolCall("1", "go_to_room", {"room": "Kitchen"}))
        self.assertTrue(result.ok)
        self.assertTrue(result.data["simulated"])
        self.assertEqual([(g.kind, g.params) for g in self.link.goals], [("go_to_room", {"room": "Kitchen"})])

    async def test_wheel_speeds_cannot_be_smuggled_in(self):
        result = await self.registry.execute(
            ToolCall("1", "go_to_room", {"room": "Kitchen", "forward_mps": 5})
        )
        self.assertFalse(result.ok)
        self.assertEqual(self.link.goals, [])

    async def test_status_reports_last_goal(self):
        await self.registry.execute(ToolCall("1", "follow", {"target": "the dog"}))
        result = await self.registry.execute(ToolCall("2", "get_robot_status", {}))
        self.assertEqual(result.data["last_goal"], "follow")


class HomeToolsTest(unittest.IsolatedAsyncioTestCase):
    async def test_delegates_by_name_and_classifies_kinds(self):
        seen = []

        async def run(name, arguments):
            seen.append((name, arguments))
            return {"ok": True}

        specs = [
            {"name": "list_devices", "description": "List.", "parameters": {"type": "object", "properties": {"room": {"type": "string"}}}},
            {"name": "control_devices", "description": "Control.", "parameters": {"type": "object", "properties": {"action": {"type": "string"}}, "required": ["action"]}},
        ]
        registry = ToolRegistry()
        register_home_tools(registry, specs, run)

        await registry.execute(ToolCall("1", "list_devices", {"room": "Kitchen"}))
        await registry.execute(ToolCall("2", "control_devices", {"action": "turn_off"}))
        self.assertEqual(seen, [("list_devices", {"room": "Kitchen"}), ("control_devices", {"action": "turn_off"})])
        self.assertEqual(registry.kind_of("list_devices"), "read")
        self.assertEqual(registry.kind_of("control_devices"), "home")


if __name__ == "__main__":
    unittest.main()

"""MILO must not keep moving after we lose track of a movement."""

import asyncio
import unittest
from unittest import mock

from milo_intelligence import Orchestrator, TextDelta, ToolCall, ToolCallRequested, prompts
from milo_intelligence.fakes import FakeTextToSpeech, RecordingSink, ScriptedModel
from milo_intelligence.tools import RobotGoal, StubRobotLink, Tool, ToolRegistry, register_motion_tools
from milo_intelligence.tools import registry as registry_module

LOGGER = "milo.intelligence.tools"


class RobotLinkFake(StubRobotLink):
    """A robot that takes the goal and sets off, then has trouble answering."""

    def __init__(self):
        super().__init__()
        self.moving = False
        self.goal_trouble = None  # None, "hang", "hang_hard" or an exception
        self.stop_trouble = []  # one entry per stop: None, "hang", an answer or an exception

    async def send_goal(self, goal):
        if goal.kind == "stop":
            trouble = self.stop_trouble.pop(0) if self.stop_trouble else None
            if trouble == "hang":
                await asyncio.sleep(60)
            if isinstance(trouble, Exception):
                raise trouble
            if trouble is not None:
                return trouble
        answer = await super().send_goal(goal)
        if answer["ok"]:
            self.moving = goal.kind != "stop"
        if goal.kind != "stop":
            if self.goal_trouble == "hang":
                await asyncio.sleep(60)
            if self.goal_trouble == "hang_hard":
                try:
                    await asyncio.sleep(60)
                except asyncio.CancelledError:
                    await asyncio.sleep(1)
            if isinstance(self.goal_trouble, Exception):
                raise self.goal_trouble
        return answer

    @property
    def kinds(self):
        return [goal.kind for goal in self.goals]


class MotionSafetyTest(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        for name, value in (("STOP_TIMEOUT_S", 0.05),):
            patcher = mock.patch.object(registry_module, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)
        self.link = RobotLinkFake()
        self.registry = ToolRegistry()
        register_motion_tools(self.registry, self.link)
        for name, tool in self.registry._tools.items():
            object.__setattr__(tool, "timeout_s", 0.05)

    async def go(self, room="Kitchen"):
        return await self.registry.execute(ToolCall("1", "go_to_room", {"room": room}))

    async def stop(self, arguments=None):
        return await self.registry.execute(ToolCall("2", "stop", arguments or {}))

    # -- A movement we lose track of is followed by a stop -------------------- #

    async def test_timeout_stops_the_robot(self):
        self.link.goal_trouble = "hang"
        result = await self.go()
        self.assertFalse(result.ok)
        self.assertFalse(self.link.moving)
        self.assertEqual(self.link.kinds, ["go_to_room", "stop"])
        self.assertTrue(result.data["stop_confirmed"])
        self.assertIn("did not finish", result.data["error"])
        self.assertIsNone(self.registry.emergency)

    async def test_stuck_handler_cannot_delay_the_stop(self):
        self.link.goal_trouble = "hang_hard"
        started = asyncio.get_running_loop().time()
        await self.go()
        self.assertLess(asyncio.get_running_loop().time() - started, 0.5)
        self.assertFalse(self.link.moving)

    async def test_lost_connection_after_sending_stops_the_robot(self):
        self.link.goal_trouble = ConnectionError("bridge went away")
        with self.assertLogs(LOGGER, level="ERROR"):
            result = await self.go()
        self.assertIn("bridge went away", result.data["error"])
        self.assertFalse(self.link.moving)

    async def test_cancelled_conversation_stops_the_robot(self):
        self.link.goal_trouble = "hang"
        turn = asyncio.create_task(self.go())
        await asyncio.sleep(0.01)
        self.assertTrue(self.link.moving)
        turn.cancel()
        with self.assertRaises(asyncio.CancelledError):
            await turn
        self.assertFalse(self.link.moving)

    async def test_stop_interrupts_a_movement_still_being_sent(self):
        self.link.goal_trouble = "hang"
        moving = asyncio.create_task(self.go())
        await asyncio.sleep(0.01)
        self.assertTrue((await self.stop()).ok)
        result = await moving
        self.assertFalse(result.ok)
        self.assertIn("interrupted by a stop", result.data["error"])
        self.assertFalse(self.link.moving)

    async def test_successful_movement_is_left_alone(self):
        self.assertTrue((await self.go()).ok)
        self.assertEqual(self.link.kinds, ["go_to_room"])

    async def test_read_and_home_timeouts_do_not_stop_the_robot(self):
        async def slow(_):
            await asyncio.sleep(60)

        for kind in ("read", "home"):
            self.registry.register(Tool(f"slow_{kind}", "Slow.", {"type": "object"}, slow, kind=kind, timeout_s=0.01))
            self.assertFalse((await self.registry.execute(ToolCall("1", f"slow_{kind}", {}))).ok)
        self.assertEqual(self.link.kinds, [])

    # -- Emergency Stop -------------------------------------------------------- #

    async def test_unconfirmed_stop_turns_on_emergency_stop(self):
        for trouble in ("hang", ConnectionError("gone"), {"ok": False}, {}, {"ok": "yes"}):
            with self.subTest(trouble=trouble):
                self.registry.release_emergency_stop()
                self.link.goal_trouble, self.link.stop_trouble = "hang", [trouble, trouble]
                with self.assertLogs(LOGGER, level="CRITICAL"):
                    result = await self.go()
                self.assertFalse(result.data["stop_confirmed"])
                self.assertIsNotNone(self.registry.emergency)

    async def test_stop_is_tried_again_before_giving_up(self):
        self.link.stop_trouble = [ConnectionError("blip")]
        self.assertTrue((await self.stop()).ok)
        self.assertIsNone(self.registry.emergency)

    async def test_emergency_stop_refuses_every_movement(self):
        await self.registry.emergency_stop("Pressed in the app.")
        sent = list(self.link.goals)
        for name, arguments in [("go_to_room", {"room": "Kitchen"}), ("come_here", {}), ("follow", {"target": "the dog"})]:
            result = await self.registry.execute(ToolCall("1", name, arguments))
            self.assertFalse(result.ok)
            self.assertTrue(result.data["emergency_stop"])
            self.assertIn("Pressed in the app.", result.data["error"])
        self.assertEqual(self.link.goals, sent)

    async def test_emergency_stop_halts_a_robot_already_moving(self):
        await self.go()
        self.assertTrue(self.link.moving)
        self.assertTrue(await self.registry.emergency_stop("Pressed in the app."))
        self.assertFalse(self.link.moving)

    async def test_stopping_and_status_still_work_in_an_emergency(self):
        await self.registry.emergency_stop("Pressed in the app.")
        self.assertTrue((await self.stop()).ok)
        status = await self.registry.execute(ToolCall("3", "get_robot_status", {}))
        self.assertTrue(status.data["emergency_stop"])

    async def test_a_confirmed_stop_does_not_release_emergency_stop(self):
        await self.registry.emergency_stop("Pressed in the app.")
        await self.stop()
        self.assertEqual(self.registry.emergency, "Pressed in the app.")

    async def test_only_a_release_allows_movement_again(self):
        await self.registry.emergency_stop("Pressed in the app.")
        self.registry.release_emergency_stop()
        self.assertTrue((await self.go()).ok)

    def test_model_is_given_no_way_to_release_it(self):
        self.assertEqual([n for n in self.registry.names() if "emergency" in n or "release" in n], [])

    async def test_stop_works_even_with_bad_arguments(self):
        for arguments in ({"right": "now"}, "now", None):
            self.link.goals.clear()
            result = await self.registry.execute(ToolCall("1", "stop", arguments))
            self.assertTrue(result.ok)
            self.assertEqual(self.link.kinds, ["stop"])

    def test_motion_tool_without_a_safe_stop_cannot_be_registered(self):
        async def noop(_):
            return {}

        with self.assertRaisesRegex(ValueError, "safe_stop"):
            self.registry.register(Tool("spin", "Spins.", {"type": "object"}, noop, kind="motion"))

    # -- The rules the robot itself has to follow ------------------------------ #

    async def test_robot_refuses_goals_in_its_own_emergency_stop(self):
        self.link.emergency_stop = True  # pressed on the robot; this process was not told
        self.assertIsNone(self.registry.emergency)
        result = await self.go()
        self.assertFalse(result.ok)
        self.assertTrue(result.data["emergency_stop"])
        self.assertFalse(self.link.moving)

    async def test_robot_drops_a_goal_that_arrives_after_a_later_stop(self):
        robot = StubRobotLink()
        await robot.send_goal(RobotGoal("stop", {}, sequence=2))
        self.assertFalse((await robot.send_goal(RobotGoal("go_to_room", {}, sequence=1)))["ok"])
        self.assertTrue((await robot.send_goal(RobotGoal("go_to_room", {}, sequence=3)))["ok"])

    # -- In a conversation ----------------------------------------------------- #

    def milo(self, *script):
        self.sink = RecordingSink()
        return Orchestrator(model=ScriptedModel(script), tools=self.registry, tts=FakeTextToSpeech(), sink=self.sink)

    async def test_next_movement_in_the_same_reply_is_not_started(self):
        self.link.goal_trouble = "hang"
        calls = [
            ToolCallRequested(ToolCall("a", "go_to_room", {"room": "Kitchen"})),
            ToolCallRequested(ToolCall("b", "follow", {"target": "the dog"})),
            ToolCallRequested(ToolCall("c", "get_robot_status", {})),
        ]
        result = await self.milo(calls, [TextDelta("That did not work. ")]).handle_text("go")
        self.assertEqual(self.link.kinds, ["go_to_room", "stop"])
        self.assertEqual([r.ok for r in result.tool_results], [False, False, True])

    async def test_failed_spoken_stop_says_so_and_turns_on_emergency_stop(self):
        self.link.stop_trouble = ["hang", "hang"]
        with self.assertLogs(LOGGER, level="CRITICAL"):
            result = await self.milo().handle_text("MILO, stop!")
        self.assertEqual(result.spoken, [prompts.REPLY_STOP_FAILED])
        self.assertIsNotNone(self.registry.emergency)


if __name__ == "__main__":
    unittest.main()

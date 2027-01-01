"""This component's logs, through the real shared LoggerManager."""

import contextlib
import io
import logging
import unittest

from common.logging.python.log_config import LogCode
from common.logging.python.logger_manager import LoggerManager
from milo_intelligence import Orchestrator, TextDelta, ToolCall, intelligence_log
from milo_intelligence.fakes import FakeTextToSpeech, RecordingSink, ScriptedModel
from milo_intelligence.intelligence_log import (
    INTELLIGENCE_LOG_CONFIGS,
    LOGGER_NAME,
    IntelligenceError,
    SafeReporter,
)
from milo_intelligence.tools import StubRobotLink, ToolRegistry, register_motion_tools


class BrokenLink(StubRobotLink):
    """Takes the goal, then loses the connection."""

    async def send_goal(self, goal):
        answer = await super().send_goal(goal)
        if goal.kind != "stop":
            raise ConnectionError("bridge went away")
        return answer


class IntelligenceLogTest(unittest.IsolatedAsyncioTestCase):
    def setUp(self):
        self.output = io.StringIO()
        with contextlib.redirect_stdout(self.output):
            self.manager = LoggerManager()
        self.addCleanup(self.manager.shutdown)
        self.manager.set_logger(LOGGER_NAME, INTELLIGENCE_LOG_CONFIGS)

    def logged(self):
        self.manager.shutdown()  # drains the queue
        return self.output.getvalue()

    def test_every_code_has_a_message_and_its_group_matches_its_level(self):
        groups = {
            name: group
            for name, group in vars(intelligence_log).items()
            if isinstance(group, type) and issubclass(group, LogCode) and group is not LogCode
        }
        self.assertEqual(len(groups), 4)
        for name, group in groups.items():
            level = getattr(logging, name.removeprefix("Intelligence").upper())
            for code in group:
                self.assertEqual(INTELLIGENCE_LOG_CONFIGS[code].level, level, code)

    async def test_turn_is_logged_in_the_shared_format(self):
        milo = Orchestrator(
            model=ScriptedModel([[TextDelta("Hi! ")]]),
            tools=ToolRegistry(logger=self.manager),
            tts=FakeTextToSpeech(),
            sink=RecordingSink(),
            logger=self.manager,
        )
        await milo.handle_text("a private request")
        line = self.logged()
        self.assertIn("[intelligence] [INFO] TurnCompleted: Conversation turn completed response_ms=", line)
        self.assertNotIn("private", line)

    async def test_failure_and_emergency_stop_are_logged_with_the_cause(self):
        tools = ToolRegistry(logger=self.manager)
        register_motion_tools(tools, BrokenLink())
        await tools.execute(ToolCall("1", "come_here", {}))
        await tools.emergency_stop("Pressed in the app.")
        await tools.execute(ToolCall("2", "come_here", {}))
        tools.release_emergency_stop()
        output = self.logged()
        for expected in [
            "[ERROR] ToolFailed: Tool failed come_here",
            "ConnectionError: bridge went away",
            "[CRITICAL] EmergencyStopActivated: Emergency Stop activated Pressed in the app.",
            "[WARNING] MotionRefused: Movement refused during Emergency Stop come_here",
            "[INFO] EmergencyStopReleased",
        ]:
            self.assertIn(expected, output)

    async def test_broken_logging_cannot_prevent_the_stop(self):
        link = BrokenLink()
        tools = ToolRegistry(logger=self.manager)
        register_motion_tools(tools, link)
        self.manager.shutdown()  # from here on, report() raises
        with self.assertLogs("milo.intelligence", level="ERROR"):
            result = await tools.execute(ToolCall("1", "come_here", {}))
        self.assertEqual([goal.kind for goal in link.goals], ["come_here", "stop"])
        self.assertTrue(result.data["stop_confirmed"])

    def test_works_without_a_manager(self):
        with self.assertLogs("milo.intelligence", level="ERROR") as logs:
            SafeReporter(None).report(IntelligenceError.SpeechFailed, "'Woof'")
        self.assertEqual(logs.records[0].getMessage(), "SpeechFailed: Could not speak a sentence 'Woof'")


if __name__ == "__main__":
    unittest.main()

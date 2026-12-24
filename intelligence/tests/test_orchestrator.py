"""Whole conversation turns, run end to end with fakes for every stage."""

import unittest

from milo_intelligence import (
    AssistantMessage,
    Orchestrator,
    State,
    TextDelta,
    ToolCall,
    ToolCallRequested,
    ToolResultsMessage,
    UserMessage,
)
from milo_intelligence import prompts
from milo_intelligence.fakes import (
    FakeAudioSource,
    FakeEndpoint,
    FakeSpeechToText,
    FakeTextToSpeech,
    FakeWakeWord,
    RecordingSink,
    ScriptedModel,
)
from milo_intelligence.tools import StubRobotLink, ToolRegistry, register_motion_tools


def text(*chunks):
    return [TextDelta(chunk) for chunk in chunks]


def call(name, arguments, call_id="c1"):
    return ToolCallRequested(ToolCall(call_id, name, arguments))


class OrchestratorTest(unittest.IsolatedAsyncioTestCase):
    def build(self, script, **options):
        self.link = StubRobotLink()
        self.tools = ToolRegistry()
        register_motion_tools(self.tools, self.link)
        self.model = ScriptedModel(script)
        self.tts = FakeTextToSpeech()
        self.sink = RecordingSink()
        self.states = []
        return Orchestrator(
            model=self.model,
            tools=self.tools,
            tts=self.tts,
            sink=self.sink,
            on_state=self.states.append,
            **options,
        )

    async def test_reply_is_spoken_sentence_by_sentence_in_order(self):
        milo = self.build([text("Hi the", "re! I am MI", "LO. Woof")])
        result = await milo.handle_text("hello")
        self.assertEqual(result.spoken, ["Hi there!", "I am MILO.", "Woof"])
        self.assertEqual(self.sink.audio, [b"Hi there!", b"I am MILO.", b"Woof"])
        self.assertEqual(result.tool_results, [])
        self.assertIsNone(result.error)

    async def test_tool_call_runs_and_its_result_goes_back_to_the_model(self):
        milo = self.build(
            [
                [call("go_to_room", {"room": "Kitchen"})],
                text("I pretended to go to the kitchen! "),
            ]
        )
        result = await milo.handle_text("go to the kitchen")

        self.assertEqual([(g.kind, g.params) for g in self.link.goals], [("go_to_room", {"room": "Kitchen"})])
        self.assertEqual(result.spoken, ["I pretended to go to the kitchen!"])
        self.assertEqual(len(self.model.requests), 2)
        second = self.model.requests[1]["messages"]
        self.assertIsInstance(second[-2], AssistantMessage)
        self.assertIsInstance(second[-1], ToolResultsMessage)
        self.assertTrue(second[-1].results[0].data["simulated"])

    async def test_model_is_shown_tool_specs_and_nothing_executable(self):
        milo = self.build([text("Okay. ")])
        await milo.handle_text("hello")
        shown = self.model.requests[0]["tools"]
        self.assertEqual({t["name"] for t in shown}, set(self.tools.names()))
        for tool in shown:
            self.assertEqual(set(tool), {"name", "description", "parameters"})

    async def test_bad_tool_call_touches_nothing_and_the_model_can_recover(self):
        milo = self.build(
            [
                [call("go_to_room", {"room": "Kitchen", "forward_mps": 9})],
                [call("open_front_door", {}, "c2")],
                text("Sorry, I can't do that. "),
            ]
        )
        result = await milo.handle_text("zoom to the kitchen")
        self.assertEqual(self.link.goals, [])
        self.assertEqual([r.ok for r in result.tool_results], [False, False])
        self.assertIn("unknown argument 'forward_mps'", result.tool_results[0].data["error"])
        self.assertIn("Unknown tool", result.tool_results[1].data["error"])
        self.assertEqual(result.spoken, ["Sorry, I can't do that."])

    async def test_several_tool_calls_run_in_the_order_given(self):
        milo = self.build(
            [
                [call("go_to_room", {"room": "Kitchen"}, "a"), call("follow", {"target": "the dog"}, "b")],
                text("Done! "),
            ]
        )
        await milo.handle_text("go to the kitchen and follow the dog")
        self.assertEqual([g.kind for g in self.link.goals], ["go_to_room", "follow"])

    async def test_stop_reflex_acts_without_asking_the_model(self):
        milo = self.build([])
        result = await milo.handle_text("MILO, stop!")
        self.assertTrue(result.reflex)
        self.assertEqual(self.model.requests, [])
        self.assertEqual([g.kind for g in self.link.goals], ["stop"])
        self.assertEqual(self.sink.events[0], ("cue", "stop"))
        self.assertEqual(result.spoken, [prompts.REPLY_STOPPING])

    async def test_stop_inside_a_request_still_goes_to_the_model(self):
        milo = self.build([text("I have no tool for music. ")])
        result = await milo.handle_text("stop the music")
        self.assertFalse(result.reflex)
        self.assertEqual(len(self.model.requests), 1)
        self.assertEqual(self.link.goals, [])

    async def test_tool_loop_is_cut_off_at_the_round_limit(self):
        endless = [[call("get_robot_status", {}, f"c{i}")] for i in range(10)]
        milo = self.build(endless, max_tool_rounds=2)
        result = await milo.handle_text("are you ok")
        self.assertEqual(len(self.model.requests), 3)
        self.assertEqual(len(result.tool_results), 2)
        self.assertEqual(result.error, "tool round limit reached")
        self.assertEqual(result.spoken, [prompts.REPLY_TOO_MANY_STEPS])

    async def test_model_failure_is_spoken_not_raised(self):
        milo = self.build([ConnectionError("network down")])
        with self.assertLogs("milo.intelligence", level="ERROR"):
            result = await milo.handle_text("hello")
        self.assertEqual(result.spoken, [prompts.REPLY_MODEL_FAILED])
        self.assertIn("network down", result.error)
        self.assertEqual(milo.state, State.IDLE)

    async def test_context_is_added_to_the_system_prompt(self):
        milo = self.build([text("Okay. ")], context=lambda: "MILO is currently in: Kitchen.")
        await milo.handle_text("turn off the light")
        self.assertTrue(self.model.requests[0]["system"].endswith("MILO is currently in: Kitchen."))

    async def test_history_carries_into_the_next_turn(self):
        milo = self.build([text("Hi! "), text("You said hello. ")])
        await milo.handle_text("hello")
        await milo.handle_text("what did I say?")
        kinds = [type(m).__name__ for m in self.model.requests[1]["messages"]]
        self.assertEqual(kinds, ["UserMessage", "AssistantMessage", "UserMessage"])

    async def test_old_turns_are_dropped_without_orphaning_tool_results(self):
        milo = self.build(
            [
                [call("get_robot_status", {})],
                text("Fine. "),
                text("Two. "),
                text("Three. "),
            ],
            max_history_turns=2,
        )
        for request in ["status?", "second", "third"]:
            await milo.handle_text(request)
        self.assertIsInstance(milo.history[0], UserMessage)
        self.assertEqual(milo.history[0].text, "second")
        self.assertFalse(any(isinstance(m, ToolResultsMessage) for m in milo.history))

    async def test_states_run_thinking_then_speaking_then_idle(self):
        milo = self.build([text("Hello. ")])
        await milo.handle_text("hi")
        self.assertEqual(self.states, [State.THINKING, State.SPEAKING, State.IDLE])

    async def test_trace_marks_every_stage_of_a_typed_turn_in_order(self):
        ticks = iter(range(1000))
        milo = self.build([text("Hello. ")], clock=lambda: float(next(ticks)))
        result = await milo.handle_text("hi")
        self.assertEqual(
            list(result.trace.summary()),
            ["start", "model_first_token", "first_sentence", "first_audio", "done"],
        )
        self.assertIsNotNone(result.trace.response_ms())

    async def test_spoken_request_runs_wake_record_transcribe_answer(self):
        milo = self.build([text("Woof! ")])
        source = FakeAudioSource([b"noise", b"WAKE", b"go ", b"fetch", b"END", b"ignored"])
        endpoint = FakeEndpoint()
        stt = FakeSpeechToText("go fetch")

        result = await milo.listen_once(source, FakeWakeWord(), endpoint, stt)

        self.assertEqual(stt.received, [b"go fetchEND"])
        self.assertEqual(endpoint.resets, 1)
        self.assertEqual(result.heard, "go fetch")
        self.assertEqual(self.sink.events, [("cue", "listening"), ("cue", "heard"), ("audio", b"Woof!")])
        self.assertEqual(list(result.trace.summary())[:3], ["wake", "speech_end", "transcribed"])
        self.assertEqual(self.states[0], State.LISTENING)

    async def test_spoken_stop_uses_the_reflex(self):
        milo = self.build([])
        source = FakeAudioSource([b"WAKE", b"x", b"END"])
        result = await milo.listen_once(source, FakeWakeWord(), FakeEndpoint(), FakeSpeechToText("Stop!"))
        self.assertTrue(result.reflex)
        self.assertEqual([g.kind for g in self.link.goals], ["stop"])

    async def test_no_wake_word_or_unfinished_speech_means_no_turn(self):
        milo = self.build([])
        silent = await milo.listen_once(FakeAudioSource([b"a", b"b"]), FakeWakeWord(), FakeEndpoint(), FakeSpeechToText("x"))
        cut_off = await milo.listen_once(FakeAudioSource([b"WAKE", b"go"]), FakeWakeWord(), FakeEndpoint(), FakeSpeechToText("x"))
        empty = await milo.listen_once(FakeAudioSource([b"WAKE", b"END"]), FakeWakeWord(), FakeEndpoint(), FakeSpeechToText("  "))
        self.assertEqual([silent, cut_off, empty], [None, None, None])
        self.assertEqual(self.model.requests, [])
        self.assertEqual(milo.state, State.IDLE)

    async def test_a_sentence_that_fails_to_synthesize_does_not_silence_the_rest(self):
        milo = self.build([text("One. Two. Three. ")])

        original = self.tts.synthesize

        async def flaky(sentence):
            if sentence == "Two.":
                raise RuntimeError("voice glitch")
            return await original(sentence)

        self.tts.synthesize = flaky
        with self.assertLogs("milo.intelligence.speech", level="ERROR"):
            result = await milo.handle_text("count")
        self.assertEqual(result.spoken, ["One.", "Three."])


if __name__ == "__main__":
    unittest.main()

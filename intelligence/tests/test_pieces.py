import unittest

from milo_intelligence.latency import TurnTrace
from milo_intelligence.safety import is_stop_command
from milo_intelligence.sentences import SentenceSplitter


class SentenceSplitterTest(unittest.TestCase):
    def test_emits_each_sentence_as_soon_as_it_completes(self):
        splitter = SentenceSplitter()
        self.assertEqual(splitter.feed("On my"), [])
        self.assertEqual(splitter.feed(" way! The kit"), ["On my way!"])
        self.assertEqual(splitter.feed("chen light is off. "), ["The kitchen light is off."])
        self.assertIsNone(splitter.flush())

    def test_flush_returns_the_unfinished_tail(self):
        splitter = SentenceSplitter()
        splitter.feed("Okay. Turning it off")
        self.assertEqual(splitter.flush(), "Turning it off")
        self.assertIsNone(splitter.flush())

    def test_does_not_split_inside_a_number(self):
        splitter = SentenceSplitter()
        self.assertEqual(splitter.feed("It is 3.5 meters away. "), ["It is 3.5 meters away."])

    def test_several_sentences_in_one_chunk(self):
        self.assertEqual(SentenceSplitter().feed("Yes! Done. Anything else? "), ["Yes!", "Done.", "Anything else?"])


class StopReflexTest(unittest.TestCase):
    def test_plain_stop_commands_match(self):
        for text in ["Stop", "stop!", "MILO, stop.", "Hey Milo stop now", "Please stop moving", "Freeze!", "halt"]:
            self.assertTrue(is_stop_command(text), text)

    def test_requests_that_merely_contain_stop_do_not_match(self):
        for text in ["Stop the music", "Don't stop", "Can you stop the TV?", "Hey MILO", "", "What does stop mean?"]:
            self.assertFalse(is_stop_command(text), text)


class TurnTraceTest(unittest.TestCase):
    def test_reports_milliseconds_and_the_silent_wait(self):
        times = iter([10.0, 10.4, 10.5, 11.1, 12.0])
        trace = TurnTrace(clock=lambda: next(times))
        for stage in ["speech_end", "transcribed", "start", "first_audio", "done"]:
            trace.mark(stage)
        self.assertEqual(trace.response_ms(), 1100.0)
        self.assertEqual(trace.summary()["done"], 2000.0)

    def test_a_stage_is_recorded_only_the_first_time(self):
        times = iter([1.0, 2.0])
        trace = TurnTrace(clock=lambda: next(times))
        trace.mark("first_audio")
        trace.mark("first_audio")
        self.assertEqual(trace.marks["first_audio"], 1.0)

    def test_typed_requests_measure_from_start(self):
        times = iter([5.0, 5.25])
        trace = TurnTrace(clock=lambda: next(times))
        trace.mark("start")
        trace.mark("first_audio")
        self.assertEqual(trace.response_ms(), 250.0)


if __name__ == "__main__":
    unittest.main()

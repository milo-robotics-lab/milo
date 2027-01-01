# Intelligence

MILO's voice and language-model side: hearing a request, deciding what to do,
and answering out loud.

```
wake word -> record -> speech-to-text -> model + tools -> text-to-speech
```

This is the first scaffolding step. Every stage is an interface with a fake
behind it, so a whole conversation turn runs in tests with no microphone, no
models and no network. Real parts replace the fakes one at a time.

## The rule this code enforces

The language model never touches anything directly. It is shown a list of tool
names and argument schemas, and the only thing it can do is ask for one of them
to be run. `ToolRegistry` then checks that the tool exists, checks the arguments
against the schema, and runs the handler under a time limit. Anything that fails
a check is returned to the model as an error and touches nothing.

Motion tools ask for goals ("go to the kitchen"), never wheel speeds. On the
robot, navigation turns a goal into `DriveCommand` messages on
`drive/autonomous`, manual driving overrides them in `DriveCommandArbiter`, and
the 200 ms drive watchdog stops the wheels if commands stop. The model cannot
reach around any of that.

One command skips the model entirely. A spoken or typed "MILO, stop" runs the
`stop` tool straight away, so stopping never waits on a network.

## When a movement goes wrong

A timeout only ends our waiting. The robot may already have the goal and be
driving. So:

- A motion tool that times out, fails or is cancelled is always followed by a stop.
- If the robot does not confirm a stop, after two tries, Emergency Stop turns on.
- While Emergency Stop is active, every motion tool is refused except `stop`.
- Only a person can release it. The model has no tool for that.
- A motion tool cannot be registered without saying how to stop it.

These checks protect against mistakes in this process. They are not enough on
their own: this process can crash, and the app can drive MILO without it. The
robot has to enforce the same rules, listed on `RobotLink` in `tools/motion.py`.
Nothing on `main` accepts goals yet, so **do not connect a real `RobotLink`
until the robot side does this.** `tests/test_motion_safety.py` shows the
expected behavior.

## Run the tests

Python 3.10 or newer, nothing to install. Run from the repository root, because
logging comes from the shared `common/` folder.

```sh
python3 -m unittest discover -s intelligence/tests -t intelligence
```

## Layout

| File | What it holds |
| --- | --- |
| `milo_intelligence/interfaces.py` | The seams: audio in, wake word, end of speech, speech-to-text, model, text-to-speech, audio out |
| `milo_intelligence/orchestrator.py` | One conversation turn, for typed (`handle_text`) and spoken (`listen_once`) requests |
| `milo_intelligence/tools/registry.py` | The tool registry and its checks |
| `milo_intelligence/tools/validation.py` | Argument checking against a tool's schema |
| `milo_intelligence/tools/motion.py` | `go_to_room`, `come_here`, `follow`, `stop`, `get_robot_status` |
| `milo_intelligence/tools/home.py` | Registers the Home Assistant tools from `milo_ha` |
| `milo_intelligence/safety.py` | The stop reflex |
| `milo_intelligence/speech.py` | Speaks sentences in order while the model is still answering |
| `milo_intelligence/sentences.py` | Cuts a streaming reply into sentences |
| `milo_intelligence/latency.py` | Per-turn timestamps for every stage |
| `milo_intelligence/intelligence_log.py` | Log codes for the shared Python `LoggerManager` |
| `milo_intelligence/prompts.py` | MILO's system prompt and fixed replies |
| `milo_intelligence/fakes.py` | Stand-ins for every stage |

## What is real and what is not

| Part | Status |
| --- | --- |
| Tool registry, validation, stop reflex, orchestrator, latency trace | Real and tested |
| Motion tools | Real definitions. `StubRobotLink` records goals and moves nothing |
| Home tools | Registration is real. `milo_ha` is not in this repository yet |
| Wake word, speech-to-text, model, text-to-speech, audio in and out | Interfaces and fakes only |

## Adding a tool

Register a `Tool` with a `lower_snake_case` name, a description written for the
model, an object schema for its arguments, an async handler, and a kind:
`read` (looks something up), `home` (changes a smart-home device) or `motion`
(moves the robot). Undeclared arguments are rejected, so the schema is the
complete list of what the model may send.

## Logging

Everything goes through the shared `LoggerManager` in `common/logging/python`,
under the name `intelligence`. Codes are in `intelligence_log.py`, grouped by
severity. The process that starts MILO makes the manager, registers the codes
and passes it in as `logger`; the example is at the top of that file.

To log something new, add a code and its message there, then call
`self._reporter.report(...)`. It never raises, because some messages are written
just before the robot is told to stop.

## Latency

Every turn carries a `TurnTrace`. `trace.summary()` gives milliseconds to each
stage, and `trace.response_ms()` gives the figure that matters: how long the
person waits in silence between finishing their sentence and MILO's first
sound. The target is about two seconds. The reply is spoken sentence by
sentence while the model is still writing, and a short cue plays the moment
speech ends.

## Next steps

1. Model client for Claude, with streaming and tool calls.
2. Moonshine for speech-to-text, tested on recorded files.
3. A voice: a cloud voice or Piper.
4. Wake word and microphone capture.
5. A bridge to the C++ bus in place of `StubRobotLink`.
6. A channel for the mobile app's typed chat.

## Needed from the rest of the system

- **Emergency Stop on the robot.** The drive arbiter is the last step before the
  wheels, so that is where it belongs: while it is on, no command gets through,
  manual or autonomous, until a person releases it. The 200 ms watchdog does not
  cover this, because navigation keeps sending fresh commands while it works on
  a goal.
- **Queued delivery on the bus.** Subscriptions keep only the newest pending
  message. That suits camera frames, but a goal or a stop must never be
  replaced by a later message before it is handled.
- **A goal topic.** Navigation needs to accept goals such as "go to room".
  The message shape should be agreed before the bridge is written.

## Conventions

Python here follows standard Python naming: `snake_case` modules and
functions, `PascalCase` classes. Directory names are `snake_case`, as in the
rest of the repository. Tests use the standard library's `unittest`, one
behavior per named test.

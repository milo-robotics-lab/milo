# Milo

Milo is a mobile home robot in early development. Our first goal is to drive
Milo from a phone and see live video while the robot collects sensor data.

Eventually, we want to be able to ask Milo to "watch the dogs while I'm gone."
Milo would need to find the dogs, follow them around the house, and report
back on what they did.

## Project goals

- Drive Milo from a mobile app and stream live video.
- Collect LiDAR scans and motion data from an inertial measurement unit (IMU).
- Build a map and locate Milo within it using simultaneous localization and mapping (SLAM).
- Navigate rooms autonomously and track moving objects with the camera.
- Understand spoken and typed requests using a local language model and respond through a speaker.
- Pick up and move objects with a robotic arm.

## System overview

| Subsystem | Responsibility |
| --- | --- |
| Core systems | Start and stop components and pass messages between them. |
| Hardware | Build the chassis, integrate sensors, and control the wheels and arm. |
| Perception | Detect and track objects in camera images. |
| Navigation | Map the environment, estimate Milo's position, and plan routes. |
| Simulation | Test robot behavior and sensor data flows in NVIDIA Isaac Sim. |
| Mobile app | Provide driving controls, live video, and robot status. |
| Intelligence | Interpret requests, plan tasks, and report results. |

## Hardware

The NVIDIA Jetson Nano is the current target for Milo's onboard computer.
We'll document the remaining hardware as we select and test it.

## Development workflow

1. Create a feature branch from the latest `main` for each task.
2. Keep each commit focused on one change.
3. Push the branch and open a pull request describing the change and how you tested it.
4. Request a review from at least one teammate.
5. Merge approved changes into `main`.

## Getting started

Clone the repository and open the project directory.

```sh
git clone https://github.com/milo-robotics-lab/milo.git
cd milo
```

We'll add build instructions for each subsystem as it becomes available.

[**milo-robotics-lab/milo**](https://github.com/milo-robotics-lab/milo)<br>
Software for Milo, a mobile home robot.

## C++ core prototype

The logger tests also require pkg-config, spdlog and magic_enum (see [Docker setup](docker/Dockerfile.dev)).
The unit tests use GoogleTest. Install it with `brew install googletest` on
macOS, or install the GoogleTest development package on Linux. For a custom
installation, pass `GTEST_PREFIX=/path/to/prefix` to Make.

With Make and a C++17 compiler on Linux or macOS, run `make test` for all suites.
Run `make demo` to run just the subscription test. It checks the exact sequence of
frames each subscriber receives while one handler is busy.

Each subscription currently has one reusable worker and one pending message.
New arrivals replace the pending message. Use this policy for streams where
only the latest value matters. Handlers run outside the bus lock and must
handle their own exceptions. Close subscriptions from the lifecycle thread.
Closing discards pending work and waits for an active callback to return.

Register consumers before producers with the component manager. Components
must clean up partial initialization if their start method throws. The manager
stops successfully started components in reverse order on failure or shutdown.

## Isaac Sim camera

The front camera sends 640 x 480 RGB8 frames at up to 30 Hz. Each frame
travels as 16 localhost UDP packets. The receiver publishes a complete
`CameraFrame` on `camera/frame` only after all 16 distinct chunks arrive.
A newer frame replaces an incomplete one. The SDL2 viewer subscribes through
Milo's bus and renders the newest available frame on the main thread.

### Run on Windows with Isaac Sim 6.0 and Ubuntu under WSLg

Install the build dependencies in Ubuntu with
`sudo apt install build-essential libgtest-dev libsdl2-dev libspdlog-dev pkg-config`. In PowerShell,
run these commands from the repository root, adjusting the Isaac Sim path
if needed.

```powershell
C:\isaacsim\python.bat simulation\MiloSimModel.py
wsl.exe -- make -j4 test build/CameraViewer
python simulation/WslViewer.py
```

Open `build/simulation/MiloScene.usda` in Isaac Sim. In the Isaac Sim Script
Editor, run the following with your checkout's absolute path, then press Play.

```python
import runpy
runpy.run_path(r"C:\path\to\milo\simulation\CameraSender.py")
```

The viewer should show the front camera and report frames per second in the
title. Pause the simulation to check that the last frame stays visible and
the title changes to **Waiting for frames**. Resume playback to restart video.

The relay connects Windows and WSL loopback interfaces on UDP port 49000.
When both ends share a Linux network namespace, run `./build/CameraViewer`
directly. This prototype uses large loopback packets and assumes one sender.

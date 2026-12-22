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

[**milo-robotics-lab/milo**](https://github.com/milo-robotics-lab/milo)<br>
Software for Milo, a mobile home robot.

## C++ core prototype

The unit tests use GoogleTest and SDL2. Install them with
`brew install googletest sdl2` on macOS or
`sudo apt install build-essential libgtest-dev libsdl2-dev` on Ubuntu. For a custom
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

## Isaac Sim prototype

From the repository root in PowerShell, generate the model using the Windows
Isaac Sim 6.0 installation. Adjust the installation path if needed.

```powershell
C:\isaacsim\python.bat simulation\MiloModel.py
```

Open `build/simulation/MiloScene.usda` in Isaac Sim. Select
`/World/Milo` in the Stage panel and press **F** in the viewport to frame
the robot. Press **Play** to let it settle. Both drives start at zero speed.
To see the onboard view, select `/World/Milo/Chassis/Camera` in the viewport
camera menu. The scene contains only a floor and lights around the robot.

Edit the defaults in `Dimensions` in [MiloModel.py](simulation/MiloModel.py)
and rerun the command. Reload both USD files in Isaac Sim after regenerating.
The generator replaces both files. Save custom environments separately and
reference `build/simulation/Milo.usda` for the robot alone.

The model uses metres, kilograms, +X forward, +Y left and +Z up. The chassis
origin is its geometric center. Axle and pivot insets are measured from the
rear and front edges respectively. Rear track equals chassis width plus
two wheel gaps plus one tire width. Camera height is measured from the floor.

The two angular drives are `Joints/LeftDrive` and `Joints/RightDrive` under
Milo. Both rotate about +Y and accept USD target velocities in degrees per
second. The caster has separate passive swivel and rolling joints. The
camera, motor housings and trim are visual geometry included in the chassis
mass. The camera defines a 4:3 view. Frame capture, streaming and keyboard
control are separate from this model.

The visible tires are cylinders. Their collision shapes are spheres with
the same rolling radius for stability on flat floors. This overestimates
tire width during side contact with obstacles.

### Drive through Milo's Bus

Run these commands from the repository root in PowerShell. Generate the
scene once and repeat that step after changing the model dimensions. It
also writes `build/simulation/WheelGeometry.txt`, the wheel radius and
track in metres used for both control and odometry. Restart both programs
after regenerating the model.

```powershell
C:\isaacsim\python.bat simulation\MiloModel.py
wsl.exe -- make -j4 build/CameraViewer
python simulation/WslViewer.py --drive
```

Leave the viewer running. Start one Isaac Sim instance in a second
PowerShell terminal at the same path.

```powershell
C:\isaacsim\isaac-sim.bat --exec (Resolve-Path simulation\BusDrive.py).Path
```

Click the **Milo camera window**. Its title changes from **Click to drive**
to **WASD / arrows**. Hold W/S to move and A/D to turn. Hold **W+D** to
drive a right-hand arc. The title shows **W+D** while both commands are
active. Release D and keep W held to go straight. A or D alone pivots
in place. While driving, the same keys steer on an approximately 0.88 m
radius so both wheels keep rolling in the direction of travel. Each axis
preserves quick taps for 100 ms. Release to brake. Space in the viewer
cancels motion immediately. Clicking away also cancels motion.
Release and press the keys again after switching windows or resuming.
Use the Isaac window for playback and camera views.

SDL displays the camera with FPS and wheel odometry in the title.
Closing the viewer stops the motor driver. Restart it with `--drive` and
release all keys before driving again.

#### Follow a key through the system

1. [SdlDriveInput](viewer/SdlDriveInput.cpp) handles keyboard events on
   the C++ viewer's main thread. It publishes a [DriveCommand](drive/DriveCommand.h)
   directly to `drive/manual` on changes and about every 20 ms. Each command
   includes a local steady-clock time, an increasing input ID, forward
   speed (±0.35 m/s) and yaw rate (±0.4 rad/s while moving, ±1.6 rad/s
   for a pivot). Keyboard input stays
   inside Milo. Isaac has no driving key bindings in this mode.
2. [DriveManager](drive/DriveManager.cpp) serializes its input callbacks
   and runs a decision every 20 ms. The arbiter expires commands after
   200 ms even if input stops. The calculator uses `v ± yaw × track / 2`
   for right (+) and left (−) wheel speeds, then converts to signed RPM.
   The manager publishes one [WheelCommand](drive/WheelCommand.h) on
   `wheel/command`. The viewer runs in manual mode. The separate
   `drive/autonomous` input is for future integration.
3. [SimulatedMotorDriver](sensor_drivers/SimulatedMotorDriver.cpp)
   multiplies RPM by six for degrees/s. [SimulatedWheels](simulation/SimulatedWheels.py)
   is the only joint writer in this mode. Each target echoes the latest
   measured encoder session and sequence. Isaac checks that it sent the
   sample within the past 250 ms and rejects older commands. After a
   timeout, pause or reset it requires a fresh zero target before moving.
   The robot can coast while braking.
4. Isaac measures the rotation of each wheel relative to the chassis and
   unwraps the angles before transmission. The motor driver's
   [WheelOdometryCalculator](sensor_drivers/WheelOdometryCalculator.cpp)
   integrates measured increments using simulation time. The driver
   publishes [WheelOdometry](sensor_drivers/WheelOdometry.h) directly on
   `wheel/odometry`. The pose starts at the rear axle midpoint of the
   first sample, with +X forward, +Y left and unwrapped yaw in radians.
   Stop/Play resets the origin. Pause/Play retains it. The Isaac panel
   shows the **chassis center in world coordinates**, a different point.

The wheel datagrams are space-separated ASCII on localhost. Isaac tracks
the age of each encoder sample on its own monotonic clock. Sample often
enough that each wheel turns less than half a revolution per Isaac update.

| Receiver | UDP port | Fields in order |
| --- | --- | --- |
| Motor driver | 49002 | `ME1 session sequence simulation_s left_rad right_rad` |
| Isaac joints | 49001 | `MW2 session sequence input_id left_deg_s right_deg_s` (ID 0 is a stop) |

On Windows, [WslDrive](simulation/WslDrive.py) forwards encoder measurements
to Linux on 49002 and returns wheel targets to Windows on 49001. Video
uses its existing independent pipe on 49000.

The optional [SDL steering test](viewer/test/SdlDriveInputTest.cpp) moves
Milo through W → W+D → W → stop and checks measured wheel odometry.
With BusDrive.py running near the center of the floor, close the viewer
and run `python simulation/WslDrive.py` in a separate PowerShell terminal.

```powershell
wsl.exe -- make build/SdlDriveInputTest
wsl.exe -- env MILO_TEST_ISAAC=1 ./build/SdlDriveInputTest --gtest_filter=SdlDriveInputTest.HeldForwardRightMovesTheSimulatedAxleThenStraightens
```

Stop the standalone relay before restarting the viewer with `--drive`.

### Drive directly in Isaac Sim

For the original standalone mode, start this script instead of BusDrive.
The optional camera viewer runs without `--drive` in this mode.

```powershell
C:\isaacsim\isaac-sim.bat --exec (Resolve-Path simulation\KeyboardDrive.py).Path
```

The main viewport starts overhead. Use the
**Front camera** and **Overhead** buttons in **Milo Drive | Camera** to
switch views. Click the viewport and check for **Ready**. Hold W or S
for forward or reverse and A or D to turn left or right. Combine keys to
drive an arc. Arrow keys also work. A quick tap gives a 0.1 second pulse.
Release held keys to brake. Space pauses or resumes Isaac Sim.
The four direction buttons nudge Milo for 0.25 seconds. Stop cancels
the current command. The panel shows the chassis position in metres.
The separate camera window displays video only. Keep keyboard focus
on the Isaac Sim viewport or the Milo Drive panel.
After pausing or switching panels, release all drive keys before driving
again. Keep the Milo Drive panel open. Use Stop then Play to reset the robot
if it leaves the 6 m floor.

The panel reports commanded speeds. Adjust `SPEED` and `TURN_RATE` in
[KeyboardDrive.py](simulation/KeyboardDrive.py) before launching to change
the defaults of 0.35 m/s and 1.6 rad/s. Opening the USD alone loads the
model without keyboard controls.

Colored markers
just outside the floor provide visual references. In this mode they have
no collision shapes and will not prevent Milo from driving off the edge.
They exist only in the driving session. The separate viewer always follows
the chassis camera, including when the driving viewport is overhead.

### Live camera over localhost

On this Windows machine the C++ application runs under Ubuntu with WSLg.
The build uses Make, a C++17 compiler and SDL2 development headers.
GoogleTest is needed for tests. From another PowerShell terminal in the
repository root, launch one viewer per driving session.

```powershell
wsl.exe -- make -j4 build/CameraViewer
python simulation/WslViewer.py
```

With this video-only command the Isaac viewport handles driving. For SDL
controls use the Bus mode above. The viewer title reports displayed
frames per second. When playback pauses or packets stop, the last frame
remains visible and the title changes to **Waiting for frames**. Closing
the viewer stops its receiver and relay. To reopen just the viewer, run
the Python command again. Run `wsl.exe -- make test` for all GoogleTests.

[CameraSender.py](simulation/CameraSender.py) runs inside Isaac Sim. It
reads the RGB annotator for `/World/Milo/Chassis/Camera` at up to 30 Hz.
Windows and WSL2 in NAT mode have separate loopback interfaces.
[WslViewer.py](simulation/WslViewer.py) receives UDP on Windows, copies
each datagram through the WSL process pipe, and sends it unchanged over
UDP on Linux. Both UDP endpoints use `127.0.0.1:49000`. When the sender
and receiver share a Linux network namespace, run `./build/CameraViewer`
directly without the relay.

The C++ [receiver](sensor_drivers/UdpCameraReceiver.cpp) publishes complete
`CameraFrame` objects on `camera/frame`. [CameraDisplay](viewer/CameraDisplay.cpp)
subscribes through the same Bus and hands the newest image to SDL's main
thread. ComponentManager starts the subscriber first and stops it last.

The local protocol uses 640 x 480 tightly packed RGB8. Each frame has 16
datagrams with a 14-byte header and 57,600 payload bytes. The header is
ASCII `ML01`, a big-endian uint64 sender monotonic timestamp in nanoseconds
used as the sequence ID, then a big-endian uint16 chunk index from 0 to 15.
The receiver ignores duplicates and abandons unfinished older frames.
`captured_at` records first packet arrival on the receiver's steady clock.
It is an estimate because the two processes may have different clock
origins. These large packets are for loopback only. No Jetson connection
or video compression is configured.

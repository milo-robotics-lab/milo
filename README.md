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
`sudo apt install build-essential libgtest-dev libsdl2-dev`. In PowerShell,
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

### Drive through Milo's Bus

Run these commands from the repository root in PowerShell. Generate the
scene once and repeat that step after changing the model dimensions. It
also writes `build/simulation/WheelGeometry.txt`, the wheel radius and
track in metres used for both control and odometry. Restart both programs
after regenerating the model.

```powershell
C:\isaacsim\python.bat simulation\MiloSimModel.py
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

#### LiDAR and IMU on the Bus

[MiloSensors.py](simulation/MiloSensors.py) mounts both sensors for the
BusDrive session. The same launch commands above start the receivers.
The colored markers have collision shapes in this mode, with gaps between
them. Both sensor frames use +X forward, +Y left and +Z up.

| Bus topic | Type and receiver | Simulated measurement |
| --- | --- | --- |
| `imu/data` | [ImuData](sensor_drivers/ImuData.h) via [UdpImuReceiver](sensor_drivers/UdpImuReceiver.cpp) | Isaac IMU at the chassis center, sampled each physics step (60 Hz by default). XYZ acceleration in m/s² including gravity, angular velocity in rad/s and orientation quaternion in XYZW order. |
| `lidar/scan` | [LidarScan](sensor_drivers/LidarScan.h) via [UdpLidarReceiver](sensor_drivers/UdpLidarReceiver.cpp) | Planar PhysX collision queries 0.165 m above the chassis center. Up to 10 scans per simulated second, 360 beams at 1° intervals, 0.10–12 m range. |

Each scan samples one pose. Beam 0 points backward at −π radians, beam 180
points forward and beam 270 points left. The scanner uses ideal distances
without noise or rolling scan distortion. Building a persistent map is a later step.

[WslDrive](simulation/WslDrive.py) relays one space-separated ASCII datagram
per sample to the same localhost port in WSL. The receivers validate packets
before publishing. A missing return is `-1` on the wire and positive infinity
on the Bus.

| UDP port | Fields in order |
| --- | --- |
| 49004 | `MI1 session sequence simulation_s imu_link ax ay az gx gy gz qx qy qz qw` |
| 49005 | `LS1 session sequence simulation_s lidar_link angle_min_rad angle_increment_rad range_min_m range_max_m count ranges_m...` |

Wheel feedback, scans and IMU samples share a session ID and physics clock.
Each stream has its own increasing sequence. Receivers drop duplicates,
out-of-order samples and packets from older sessions. Pause/Play preserves the
session. Stop/Play starts a new one. Bus subscribers can miss samples if
they process messages more slowly than the publisher.

#### ROS 2 feedback

The optional [Ros2Bridge](ros2/Ros2Bridge.cpp) runs inside Milo as
`/milo_bridge`. It publishes from the Bus workers. The external
[GoogleTest subscriber](ros2/test/Ros2DeliveryTest.cpp) links only ROS 2
and GoogleTest. Both use local discovery in the same Ubuntu WSL instance.

| Bus source | ROS topic | Message | Frame |
| --- | --- | --- | --- |
| `lidar/scan` | `/scan` | sensor_msgs/msg/LaserScan | lidar_link |
| `imu/data` | `/imu/data` | sensor_msgs/msg/Imu | imu_link |
| `wheel/odometry` | `/wheel/odometry` | nav_msgs/msg/Odometry | odom → base_link at the rear axle |
| Wheel simulation time | `/clock` | rosgraph_msgs/msg/Clock | Simulation seconds |

Build from the repository root in Ubuntu 24.04 with the ROS 2 Jazzy apt
repository configured, SDL2 and GoogleTest development packages installed.

```bash
sudo apt install cmake ros-jazzy-{ament-cmake,rclcpp,sensor-msgs,nav-msgs,rosgraph-msgs,rmw-fastrtps-cpp,ros2topic,ros2node}
source /opt/ros/jazzy/setup.bash
cmake -S ros2 -B build/ros2 -DCMAKE_BUILD_TYPE=Release
cmake --build build/ros2 -j4
```

In PowerShell, run `python simulation/WslViewer.py --drive --ros2` as the
only viewer. Launch RoomDrive in a separate terminal as described below.
At the default starting pose, leave Milo stationary and run in WSL

```bash
source /opt/ros/jazzy/setup.bash
export ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST
./build/ros2/Ros2DeliveryTest --gtest_output=xml:build/RosDelivery.xml
```

For another stationary pose, set `MILO_EXPECT_FRONT_M` to the independently
measured front range in metres. The test checks advancing timestamps,
frame IDs, scan dimensions, front distance, gravity, gyro, odometry and clock.
Scan and IMU subscribers use sensor-data QoS. Each scan represents one
instant with a nominal 0.1 s period. Restarting Milo resets the wheel
odometry origin. TF, calibrated covariances, fusion and SLAM remain pending.

#### Furnished LiDAR room

Keep `python simulation/WslViewer.py --drive` running and close any other
Milo simulation first. With the generated model in place, launch from
the repository root in a second PowerShell terminal.

```powershell
C:\isaacsim\isaac-sim.bat --exec (Resolve-Path simulation\RoomDrive.py).Path
```

[MiloRoom.py](simulation/MiloRoom.py) builds an 8 × 6 m interior in the USD
session layer. Launching the original `BusDrive.py` again restores the marker
course. The overhead view looks down with +X to the right and +Y up. The
ceiling and visible lintels are omitted so the robot stays visible as it
passes through the doors. Furniture is stationary. The LiDAR sees the
geometry at its scan height, including individual chair and table legs.
The rug and floorboards share one smooth floor collider.

**Try the loop.** Click the SDL viewer and drive straight through the 1.10 m
opening. When the Isaac position panel reads about X = 2.7 m, release W,
pivot right to face the bottom of the overhead view and drive to about
Y = −1.95 m. Pivot right again and drive through the 0.90 m opening into
the living area. Stop then Play in Isaac resets the starting pose.

At rest, the center beam (`ranges_m[180]`) sees the cabinet panel about
4.39 m ahead. Beam 125 looks 55° right through the narrower doorway to
the south wall about 3.66 m away. The
closest return at the start is a coffee table leg about 1.02 m away.

To repeat the [live room checks](sensor_drivers/test/RoomScanTest.cpp),
close the viewer, reset RoomDrive with Stop then Play and run
`python simulation/WslDrive.py`. In another terminal, run

```powershell
wsl.exe -- make build/RoomScanTest
wsl.exe -- env MILO_TEST_ROOM=1 ./build/RoomScanTest
```

The first test checks the starting scan. The second drives through both
doorways using IMU heading and LiDAR distances on a fixed route. Reset
the simulation and stop the relay before restarting the viewer. These
checks use the default room dimensions and require no ROS installation.

#### Check sensors and steering on the marker course

Both optional tests move Milo. Close the SDL viewer, use **Stop** then
**Play** in BusDrive to restore the default starting pose, and run
`python simulation/WslDrive.py` in place of the viewer. In another
PowerShell terminal at the repository root, run the
[live sensor test](sensor_drivers/test/SimulatedSensorsTest.cpp). It checks
the front marker distance and gravity at rest, then compares the change
in range and gyro rate against wheel odometry during a drive and turn.

```powershell
wsl.exe -- make build/SimulatedSensorsTest
wsl.exe -- env MILO_TEST_ISAAC=1 ./build/SimulatedSensorsTest
```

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

In standalone mode the LiDAR and IMU are disabled. Colored markers
just outside the floor provide visual references. In this mode they have
no collision shapes and will not prevent Milo from driving off the edge.
They exist only in the driving session. The separate viewer always follows
the chassis camera, including when the driving viewport is overhead.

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

## Build and test

Use CMake 3.20 or newer and a C++17 compiler. The [development containers](docker/README.md)
include the standalone dependencies. For a native build on Ubuntu, install them with

```sh
sudo apt install build-essential cmake git libgtest-dev libsdl2-dev libspdlog-dev
```

On macOS with Homebrew, run `brew install cmake googletest sdl2 spdlog`.
For dependencies in a custom prefix, pass `-DCMAKE_PREFIX_PATH=/path/to/prefix` to CMake.
On either platform, if the magic_enum headers aren't installed, use the
same version as the containers and configure CMake in the same shell.

```sh
git clone --depth 1 --branch v0.9.8 https://github.com/Neargye/magic_enum.git build/deps/magic_enum
export CMAKE_INCLUDE_PATH="$PWD/build/deps/magic_enum/include${CMAKE_INCLUDE_PATH:+:$CMAKE_INCLUDE_PATH}"
```

The default build includes [ROS 2](#ros-2-feedback). To build and run the
standalone suites without ROS, use a separate build directory.

```sh
cmake -S . -B build/core -DBUILD_ROS2=OFF
cmake --build build/core -j4
ctest --test-dir build/core --output-on-failure
```

Use `ctest --test-dir build/core -R '^SubscriptionTest$' --output-on-failure`
to check the exact frame sequence each subscriber receives while one handler
is busy. Substitute `LoggerTest` to run the logging suite.

## C++ core prototype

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

Build the [ROS 2 targets](#ros-2-feedback) in WSL first. The launcher starts
the camera, keyboard controls, sensor receivers and ROS 2 driving together.
Add `--rviz` to open RViz. The camera relay uses UDP port 49000.

Run these commands from the repository root in PowerShell. Generate the
scene once and repeat that step after changing the model dimensions. It
also writes `build/simulation/WheelGeometry.txt`, the wheel radius and
track in metres used for both control and odometry. Restart both programs
after regenerating the model.

```powershell
C:\isaacsim\python.bat simulation\MiloSimModel.py
python simulation/WslEnvironmentLauncher.py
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
Pause the simulation to check that the last frame stays visible and the
title changes to **Waiting for frames**. Resume playback to restart video.
Closing the viewer stops the drive process. Release all keys before restarting.

#### Follow a key through the system

1. [SdlDriveInput](viewer/SdlDriveInput.cpp) handles keyboard events on
   the C++ viewer's main thread. It publishes a [DriveCommand](core_systems/DriveCommand.h)
   directly to `drive/manual` on changes and about every 20 ms. Each command
   includes a local steady-clock time, an increasing input ID, forward
   speed (±0.35 m/s) and yaw rate (±0.4 rad/s while moving, ±1.6 rad/s
   for a pivot). Keyboard input stays
   inside Milo. Isaac has no driving key bindings in this mode.
2. [Ros2Bridge](ros2/Ros2Bridge.cpp) forwards the requested forward and
   turning speeds to `/drive/manual` as a stamped twist. Idle heartbeats
   go to `/drive/idle` so they cannot cancel navigation. The timestamp
   preserves the age of the input across the two WSL processes.
3. [MiloRos](ros2/Main.cpp) hosts the static broadcaster, [IsaacDrive](ros2/drive/IsaacDrive.cpp)
   and the standard ROS 2 [Controller Manager](ros2/drive/DriveSetup.cpp) in one process.
   [RosRuntime](ros2/RosRuntime.cpp) owns the manager and runs each control cycle.
   The manager chains [Milo's arbiter](ros2/drive/DriveArbiterController.cpp) to
   `diff_drive_controller` and owns both controllers' lifecycles and interfaces.
   The arbiter expires manual requests after 200 ms. Each fresh encoder sample
   drives one manager read, update and write cycle using simulation time.
4. [IsaacWheelSystem](ros2/drive/IsaacWheelSystem.cpp) exchanges wheel positions and
   target velocities with the manager. IsaacDrive converts wheel targets from rad/s to degrees/s and echoes
   the encoder session and sequence. The controller output timestamp in nanoseconds
   orders both sources. Zero means watchdog stop. [SimulatedWheels](simulation/SimulatedWheels.py)
   rejects stale replies after 250 ms and requires neutral before motion
   after a timeout, pause or reset.
5. The controller estimates pose from measured wheel positions relative
   to the first sample of each Isaac session. IsaacDrive publishes the
   matching simulation clock. The bridge forwards `/wheel/odometry`
   to the viewer on Milo's bus. The returned pose uses the rear axle
   midpoint, +X forward and +Y left. Its local sequence counts received
   odometry messages. The viewer starts a new count when time rewinds.

The wheel datagrams are space-separated ASCII on localhost. Isaac tracks
the age of each encoder sample on its own monotonic clock. Sample often
enough that each wheel turns less than half a revolution per Isaac update.

| Receiver | UDP port | Fields in order |
| --- | --- | --- |
| IsaacDrive | 49002 | `ME1 session sequence simulation_s left_rad right_rad` |
| Isaac joints | 49001 | `MW2 session sequence input_id left_deg_s right_deg_s` (ID 0 is a stop) |

On Windows, [WslDriveRelay](simulation/WslDriveRelay.py) forwards encoder measurements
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
without noise or rolling scan distortion. SLAM Toolbox accumulates scans into a map.

[WslDriveRelay](simulation/WslDriveRelay.py) relays one space-separated ASCII datagram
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

The [Ros2Bridge](ros2/Ros2Bridge.cpp) runs inside Milo as
`/milo_bridge`. It publishes from the Bus workers. The external
[GoogleTest subscriber](ros2/test/Ros2DeliveryTest.cpp) links only ROS 2
and GoogleTest. Both use local discovery in the same Ubuntu WSL instance.

| Source | ROS topic | Message | Frame |
| --- | --- | --- | --- |
| `drive/manual` | `/drive/manual` | geometry_msgs/msg/TwistStamped | base_link |
| `lidar/scan` | `/scan` | sensor_msgs/msg/LaserScan | lidar_link |
| `imu/data` | `/imu/data` | sensor_msgs/msg/Imu | imu_link |
| ROS 2 differential drive | `/wheel/odometry` | nav_msgs/msg/Odometry | odom → base_link at the rear axle |
| Planar EKF | `/odometry/filtered` | nav_msgs/msg/Odometry | odom → base_link and dynamic TF |
| Isaac wheel interface | `/clock` | rosgraph_msgs/msg/Clock | Simulation seconds |

Build from the repository root in Ubuntu 24.04 with the ROS 2 Jazzy apt
repository configured and the [C++ dependencies](#build-and-test) installed.
If you previously configured `ros2` as a standalone project, move the old
`build/ros2` directory aside first. Keep `build/simulation` for the launcher.

```bash
sudo apt install ros-jazzy-{ament-cmake,rclcpp,sensor-msgs,nav-msgs,rosgraph-msgs,rmw-fastrtps-cpp,ros2topic,ros2node,tf2-ros,ros2launch,launch-ros,controller-manager,diff-drive-controller,robot-localization,std-srvs,slam-toolbox,nav2-lifecycle-manager,nav2-map-server}
sudo apt install ros-jazzy-nav2-{msgs,planner,controller,bt-navigator,behaviors,navfn-planner,regulated-pure-pursuit-controller} ros-jazzy-rclcpp-action
source /opt/ros/jazzy/setup.bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_ROS2=ON
cmake --build build -j4
ctest --test-dir build --output-on-failure
```

CTest runs the standalone suites and two ROS driving suites on local domain
97. The checks that require live publishers or Isaac Sim are built under
`build/ros2` and run separately as described below.

[WslEnvironmentLauncher.py](simulation/WslEnvironmentLauncher.py) starts
[Milo.launch.py](ros2/launch/Milo.launch.py) inside WSL.
By default this starts [MiloCoreSystems](core_systems/Main.cpp) for Core Systems and SDL
and [MiloRos](ros2/Main.cpp) for ROS 2. Tests that bring their own bus and ROS bridge use
`start_core_systems:=false` to run MiloRos alone with driving enabled. Override
`profile` and `wheel_geometry` to use different mount and wheel files.
Closing the viewer stops the drive interface and static broadcaster. Start Isaac Sim separately.

If you generated the model before the frame export was added, run
`C:\isaacsim\python.bat simulation\MiloSimModel.py --frames-only` in PowerShell first.

In PowerShell, run `python simulation/WslEnvironmentLauncher.py` as the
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
odometry origin.

#### Local motion estimate

[RosRuntime](ros2/RosRuntime.cpp) hosts the Jazzy `robot_localization` EKF
inside MiloRos. Driving starts the simulation clock. Once it advances,
`milo_ekf` fuses wheel forward speed, the zero lateral speed constraint,
wheel yaw rate and IMU yaw rate in 2D. It skips encoder-derived pose,
simulated orientation and acceleration. The filter targets 30 Hz in simulation
time and starts fresh on a new encoder session. SDL still shows raw wheel odometry.

Initial standard deviations are 0.02 m/s for both planar wheel speeds,
0.05 rad/s for wheel yaw rate and 0.02 rad/s for gyro rates. These are
simulation tuning assumptions. Compare with Isaac ground truth before
relying on the relative weights, particularly during slip.

Run `./build/ros2/MiloDrivePipelineTest` in WSL without Isaac to exercise
synthetic wheel and IMU feedback. During an Isaac run, inspect the estimate
with `ros2 topic echo /odometry/filtered --once` or
`/opt/ros/jazzy/lib/tf2_ros/tf2_echo odom base_link`.

#### Fixed TF2 frames

[Milo.launch.py](ros2/launch/Milo.launch.py)
loads the [frame parameters](ros2/launch/StaticTransformParameters.py) and starts
`MiloRos`, which runs one [C++ broadcaster](ros2/MiloStaticTransforms.cpp) named
`/milo_static_transforms`. It sends all six transforms in one message on
`/tf_static` and stays alive so listeners can join later.

The wheel odometry child frame and the parent
of the sensor mounts are both `base_link`, centered on the rear axle at
wheel hub height. X points forward, Y left and Z up. The axle is 0.065 m
above the floor with the default wheels. No floor offset is added to TF.

| Frame | X, Y, Z from axle (m) | Orientation |
| --- | --- | --- |
| chassis_link | 0.125, 0, 0.0675 | Body axes |
| front_bumper_link | 0.325, 0, 0.0675 | Center of front chassis face |
| imu_link | 0.125, 0, 0.0675 | Body axes |
| lidar_link | 0.125, 0, 0.2325 | Body axes |
| camera_link | 0.331, 0, 0.175 | 10° down |
| camera_optical_frame | Same origin as camera_link | X right, Y down, Z forward |

The model generator reads the wheel, shell and camera positions from USD.
The simulation and generator both read [SensorMounts.json](simulation/SensorMounts.json)
for the IMU offset and centered LiDAR height **relative to the chassis**.
After editing these mounts, refresh the frames in PowerShell and restart both programs.

```powershell
C:\isaacsim\python.bat simulation\MiloSimModel.py --frames-only
```

After changing model dimensions, regenerate the full model instead.

**Physical robot.** Copy `build/simulation/TfFrames.json` to a separate
file such as `~/MiloHardware.json`. Replace each `xyz_m` with the measured
offset **from the rear axle midpoint** in metres. Set `rpy_deg` to roll,
pitch and yaw in degrees about X, Y and Z respectively. Positive pitch aims
forward down. Measure to the camera optical center and use the camera's
forward, left, up axes. The launch file adds the optical axis conversion.
This profile only configures mounts. Calibrate wheel radius and track separately.

To inspect the transforms in WSL, close the viewer and run from the repository root.
Omit the profile argument for Isaac geometry.

```bash
source /opt/ros/jazzy/setup.bash
export ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST
ros2 launch ros2/launch/Milo.launch.py start_core_systems:=false profile:="$HOME/MiloHardware.json"
```

Use a second WSL terminal with the same ROS environment to inspect any
profile. The GoogleTests expect the default simulation dimensions.

```bash
/opt/ros/jazzy/lib/tf2_ros/tf2_echo base_link lidar_link
# Stop tf2_echo with Ctrl+C before running the tests.
./build/ros2/MiloFramesTest
```

The fixed tree is available on `/tf_static` without a running simulator.

#### Live mapping

SLAM Toolbox starts with Milo. It uses `/scan` and the EKF transform to build
`/map` and publish `map → odom`. Wait for Isaac to play before inspecting the
map. Restart the environment after a scene reset to start a fresh map.
Save the occupancy grid from a sourced WSL shell with
`/opt/ros/jazzy/lib/nav2_map_server/map_saver_cli -f build/MiloMap`.

#### Driving to a destination

Nav2 starts alongside mapping. Its global costmap uses the live map and its
local costmap uses LiDAR. [Navigation.yaml](ros2/config/Navigation.yaml)
assumes the default chassis dimensions and rear axle origin. The lifecycle
manager disables heartbeat timeouts so pausing Isaac does not reset the stack.

Wait for the map and active navigation servers, then use **2D Goal Pose**
in RViz. Click in known free space, drag to set the final heading and release.
Milo starts driving along the orange plan. Click the SDL camera window and
press WASD or an arrow key to take control, or press Space to stop. Releasing
the key leaves Milo stopped. Select a fresh goal to resume autonomous driving.

[NavigationGoalManager](ros2/drive/NavigationGoalManager.cpp) receives
`/goal_pose` and checks drive ownership before sending a Nav2 action.
Only one goal runs at a time. A replacement waits for the previous goal
to finish canceling. The arbiter blocks stamped `/nav2/cmd_vel` commands
on manual takeover without waiting for Nav2. Both velocity commands and
the idle viewer heartbeat expire after 200 ms. Use `/goal_pose` for all
destinations, since direct Nav2 action clients bypass the ownership request.

With the normal viewer and RoomDrive running at the starting pose, run the
following in WSL without another navigation goal. The test drives the
simulated robot toward (1, 0) in the map frame and checks the path, goal
result and stopped wheel odometry.

```bash
source /opt/ros/jazzy/setup.bash
export ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST
MILO_TEST_ROOM=1 ./build/ros2/NavigationTest
```

#### RViz2 while driving

Install RViz2 once in WSL with `sudo apt install ros-jazzy-rviz2`.
After the ROS 2 build and frame generation above, run the following
from the repository root in two PowerShell terminals. Use one viewer
and one Isaac instance at a time.

```powershell
python simulation/WslEnvironmentLauncher.py --rviz
```

```powershell
C:\isaacsim\isaac-sim.bat --exec (Resolve-Path simulation\RoomDrive.py).Path
```

Click the SDL camera window for WASD driving. In RViz2, double-click
**Mapping** for a map-fixed view or **Driving** to follow the rear axle.
Sensor mounts zooms in on the rigid frames. Under **Milo
frames**, toggle **Show Names** for labels or expand **Frames** to
isolate individual axes. The IMU and chassis share an origin.

[Milo.rviz](ros2/config/Milo.rviz) uses best-effort delivery for `/scan` and
the launch file enables simulation time. RViz2 displays the current
scan over the accumulated map. Close SDL to stop the group.
To reopen just RViz2 while the ROS viewer is running, in WSL run

```bash
source /opt/ros/jazzy/setup.bash
export ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST
rviz2 -d ros2/config/Milo.rviz --ros-args -p use_sim_time:=true
```

#### Furnished LiDAR room

Keep `python simulation/WslEnvironmentLauncher.py` running and close any other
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

#### Run the live ROS 2 tests

Close the SDL viewer. Start the simulation named below and use **Stop** then
**Play** to reset its starting pose before each suite. Run
`python simulation/WslDriveRelay.py` in PowerShell. In two WSL terminals
at the repository root, source `/opt/ros/jazzy/setup.bash` and set
`export ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST`.

In the first terminal, start the ROS 2 driving process without the viewer.
Each test supplies its own commands through the bridge.

```bash
ros2 launch ros2/launch/Milo.launch.py start_core_systems:=false
```

In the second terminal, run one command for the active scene.

- **RoomDrive.py** — [RoomScanTest](ros2/test/RoomScanTest.cpp) checks the
  starting scan and drives through both doorways using IMU heading and LiDAR distances.
- **BusDrive.py** — [SimulatedSensorsTest](ros2/test/SimulatedSensorsTest.cpp)
  checks the front marker distance and gravity, then compares LiDAR and gyro
  readings with wheel odometry while moving and turning.
- **BusDrive.py** — [IsaacSteeringTest](ros2/drive/test/IsaacSteeringTest.cpp)
  sends W → W+D → W → stop through SDL input and checks measured odometry.

```bash
MILO_TEST_ROOM=1 ./build/ros2/RoomScanTest
MILO_TEST_ISAAC=1 ./build/ros2/SimulatedSensorsTest
MILO_TEST_ISAAC=1 ./build/ros2/IsaacSteeringTest
```

Stop the drive process and standalone relay before restarting the viewer.

#### Run the ROS 2 driving tests without Isaac Sim

Use a WSL terminal with Jazzy sourced.
Reserve local ROS domain 97 for these tests. The pipeline test uses fake
wheel packets on temporary UDP ports.

```bash
ctest --test-dir build -R '^(DriveSetupTest|MiloDrivePipelineTest)$' --output-on-failure
```

### Drive directly in Isaac Sim

For the original standalone mode, start this script instead of BusDrive.
Keep the WSL launcher closed in this mode.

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
Keep keyboard focus on the Isaac Sim viewport or the Milo Drive panel.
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
They exist only in the driving session.

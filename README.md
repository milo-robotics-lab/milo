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

### Run the furnished sensor scene

Build from the repository root in Ubuntu 24.04 under WSLg with ROS 2 Jazzy
configured. The camera, IMU and LiDAR receivers run together in MiloCoreSystems.

~~~bash
sudo apt install build-essential cmake libgtest-dev libsdl2-dev ros-jazzy-{ament-cmake,rclcpp,sensor-msgs,nav-msgs,rosgraph-msgs,rmw-fastrtps-cpp,geometry-msgs,tf2-ros,tf2-msgs,ros2launch,launch-ros,rviz2,controller-manager,diff-drive-controller}
source /opt/ros/jazzy/setup.bash
cmake -S ros2 -B build/ros2 -DCMAKE_BUILD_TYPE=Release
cmake --build build/ros2 -j4
~~~

In PowerShell, generate the model and start the viewer.

~~~powershell
C:\isaacsim\python.bat simulation\MiloSimModel.py
python simulation/WslEnvironmentLauncher.py
~~~

In another PowerShell terminal, start Isaac Sim 6.0 with Milo parked in the room.

~~~powershell
C:\isaacsim\isaac-sim.bat --exec (Resolve-Path simulation\RoomDrive.py).Path
~~~

The viewer displays the camera on the Core Systems bus. The ROS 2 bridge
publishes the laser scan on /scan and IMU readings on /imu/data.
The ROS 2 wheel interface publishes simulation time on /clock. The differential drive controller publishes /wheel/odometry from encoder measurements. Run the independent
ROS 2 subscriber from a WSL terminal to check the sensor streams. The front
beam should see a cabinet 4.39 m ahead and the IMU should read gravity at rest.

~~~bash
source /opt/ros/jazzy/setup.bash
export ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST
./build/ros2/Ros2DeliveryTest
~~~

#### LiDAR and IMU on the Bus

[MiloSensors.py](simulation/MiloSensors.py) mounts both sensors for the
RoomDrive session. The same launch commands above start the receivers.
Both sensor frames use +X forward, +Y left and +Z up.

| Bus topic | Type and receiver | Simulated measurement |
| --- | --- | --- |
| `imu/data` | [ImuData](sensor_drivers/ImuData.h) via [UdpImuReceiver](sensor_drivers/UdpImuReceiver.cpp) | Isaac IMU at the chassis center, sampled each physics step (60 Hz by default). XYZ acceleration in m/s² including gravity, angular velocity in rad/s and orientation quaternion in XYZW order. |
| `lidar/scan` | [LidarScan](sensor_drivers/LidarScan.h) via [UdpLidarReceiver](sensor_drivers/UdpLidarReceiver.cpp) | Planar PhysX collision queries 0.165 m above the chassis center. Up to 10 scans per simulated second, 360 beams at 1° intervals, 0.10–12 m range. |

Each scan samples one pose. Beam 0 points backward at −π radians, beam 180
points forward and beam 270 points left. The scanner uses ideal distances
without noise or rolling scan distortion. Building a persistent map is a later step.

[WslDriveRelay](simulation/WslDriveRelay.py) relays one space-separated ASCII datagram
per sample to the same localhost port in WSL. The receivers validate packets
before publishing. A missing return is `-1` on the wire and positive infinity
on the Bus.

| UDP port | Fields in order |
| --- | --- |
| 49004 | `MI1 session sequence simulation_s imu_link ax ay az gx gy gz qx qy qz qw` |
| 49005 | `LS1 session sequence simulation_s lidar_link angle_min_rad angle_increment_rad range_min_m range_max_m count ranges_m...` |

Scans and IMU samples share a session ID and physics clock.
Each stream has its own increasing sequence. Receivers drop duplicates,
out-of-order samples and packets from older sessions. Pause/Play preserves the
session. Stop/Play starts a new one. Bus subscribers can miss samples if
they process messages more slowly than the publisher.

#### Fixed TF2 frames

[Milo.launch.py](ros2/launch/Milo.launch.py)
loads the [frame parameters](ros2/launch/StaticTransformParameters.py) and starts
`MiloRos`, which runs one [C++ broadcaster](ros2/MiloStaticTransforms.cpp) named
`/milo_static_transforms`. It sends all six transforms in one message on
`/tf_static` and stays alive so listeners can join later.

The parent of the sensor mounts is `base_link`, centered on the rear axle at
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

With the viewer running, use the same ROS environment to check the transforms.

~~~bash
./build/ros2/MiloFramesTest
~~~

#### View the LiDAR scan in RViz2

Close the running viewer, then run the following from PowerShell.

~~~powershell
python simulation/WslEnvironmentLauncher.py --rviz
~~~

RViz uses the rear axle as its fixed frame. The colored scan points show
where the LiDAR sees the walls, furniture and gaps between rooms.

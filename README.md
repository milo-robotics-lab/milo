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

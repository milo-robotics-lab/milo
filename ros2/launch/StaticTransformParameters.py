"""Validate the mount profile and convert its poses to ROS parameters."""

import json
import math
from pathlib import Path

FRAMES = {"chassis_link", "front_bumper_link", "imu_link", "lidar_link", "camera_link"}


def frame_parameters(profile):
    path = Path(profile).expanduser()
    frames = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(frames, dict) or set(frames) != FRAMES:
        raise ValueError(f"{path} must define exactly {sorted(FRAMES)} relative to base_link")

    # ROS camera optical axes are right, down, forward in camera_link coordinates.
    frames["camera_optical_frame"] = {"xyz_m": [0, 0, 0], "rpy_deg": [-90, 0, -90]}
    parameters = {"frames": list(frames)}
    for child, pose in frames.items():
        if not isinstance(pose, dict) or set(pose) != {"xyz_m", "rpy_deg"}:
            raise ValueError(f"{child} needs xyz_m and rpy_deg")
        for key, vector in pose.items():
            if not isinstance(vector, list) or len(vector) != 3 or not all(
                    type(v) in (int, float) and math.isfinite(v) for v in vector):
                raise ValueError(f"{child}.{key} must contain three finite numbers")
        parameters[child] = [float(v) for v in pose["xyz_m"]] + [
            math.radians(v) for v in pose["rpy_deg"]
        ]
    return parameters

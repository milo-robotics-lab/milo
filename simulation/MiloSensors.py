"""Chassis-mounted physics sensors and localhost telemetry for BusDrive."""

from math import cos, pi, sin, tau
import json
from pathlib import Path
import socket

from omni.physx import get_physx_scene_query_interface
from isaacsim.core.simulation_manager import SimulationEvent, SimulationManager
from isaacsim.sensors.experimental.physics import IMU, IMUSensor
from pxr import Gf, Usd, UsdGeom


class MiloSensors:
    RAYS = 360
    SCAN_HZ = 10
    MIN_M, MAX_M = 0.10, 12.0
    MOUNTS = json.loads(Path(__file__).with_name("SensorMounts.json").read_text(encoding="utf-8"))
    LIDAR_Z = MOUNTS["lidar_z_m"]
    IMU_PORT, LIDAR_PORT = 49004, 49005

    def __init__(self, stage, root, session_id):
        self.session_id = session_id
        self.session = None
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.setblocking(False)
        body = root + "/Chassis"
        angles = [-pi + i * tau / self.RAYS for i in range(self.RAYS)]
        self.directions = [Gf.Vec3d(cos(a), sin(a), 0.) for a in angles]
        self.query = get_physx_scene_query_interface()
        with Usd.EditContext(stage, stage.GetSessionLayer()):
            self.add_housing(stage, body)
            imu_path = body + "/Imu"
            lidar_path = body + "/Lidar"
            if not stage.GetPrimAtPath(imu_path):
                IMU.create(imu_path, translations=[self.MOUNTS["imu_xyz_m"]])
            if not stage.GetPrimAtPath(lidar_path):
                UsdGeom.Xform.Define(stage, lidar_path).AddTranslateOp().Set(Gf.Vec3d(0, 0, self.LIDAR_Z))
        self.imu = IMUSensor(imu_path)
        self.lidar = UsdGeom.Xformable(stage.GetPrimAtPath(lidar_path))
        self.callback = SimulationManager.register_callback(
            self.step, event=SimulationEvent.PHYSICS_POST_STEP, order=100)

    def add_housing(self, stage, body):
        # Visual only. No collider in the plane of the rays.
        if stage.GetPrimAtPath(body + "/LidarPost"):
            return
        deck = stage.GetPrimAtPath(body + "/Deck").GetAttribute("xformOp:translate").Get()[2]
        for name, radius, height, z, color in (
            ("LidarPost", .015, self.LIDAR_Z - deck, (self.LIDAR_Z + deck) / 2, (.12, .14, .17)),
            ("LidarBand", .042, .035, self.LIDAR_Z, (.02, .035, .05)),
            ("LidarCap", .043, .009, self.LIDAR_Z + .022, (.05, .65, .66)),
        ):
            part = UsdGeom.Cylinder.Define(stage, body + "/" + name)
            part.CreateHeightAttr(height)
            part.CreateRadiusAttr(radius)
            part.AddTranslateOp().Set(Gf.Vec3d(0, 0, z))
            part.CreateDisplayColorAttr([color])

    def send(self, port, text):
        try:
            self.sock.sendto(text.encode("ascii"), ("127.0.0.1", port))
        except (BlockingIOError, ConnectionResetError):
            pass

    def step(self, dt, context):
        session = self.session_id()
        if self.session != session:
            self.session = session
            self.imu_seq = self.lidar_seq = 0
            self.last_imu = -1.
            self.next_scan = 0.
        imu = self.imu.get_sensor_reading(read_gravity=True)
        if imu.is_valid and imu.time > self.last_imu:
            self.last_imu = imu.time
            self.imu_seq += 1
            values = (imu.linear_acceleration_x, imu.linear_acceleration_y, imu.linear_acceleration_z,
                      imu.angular_velocity_x, imu.angular_velocity_y, imu.angular_velocity_z,
                      imu.orientation_x, imu.orientation_y, imu.orientation_z, imu.orientation_w)
            self.send(self.IMU_PORT, f"MI1 {session} {self.imu_seq} {imu.time} imu_link " +
                      " ".join(map(str, values)))

    def scan(self, seconds):
        if self.session != self.session_id() or seconds + 1e-6 < self.next_scan:
            return
        self.next_scan = (int((seconds + 1e-6) * self.SCAN_HZ) + 1) / self.SCAN_HZ
        self.lidar_seq += 1
        pose = self.lidar.ComputeLocalToWorldTransform(Usd.TimeCode.Default())
        origin = tuple(pose.ExtractTranslation())
        ranges = []
        for direction in self.directions:
            ray = tuple(pose.TransformDir(direction).GetNormalized())
            hit = self.query.raycast_closest(origin, ray, self.MAX_M)
            distance = hit["distance"] if hit["hit"] else -1
            ranges.append(f"{distance:.5f}" if self.MIN_M <= distance <= self.MAX_M else "-1")
        self.send(self.LIDAR_PORT,
                  f"LS1 {self.session} {self.lidar_seq} {seconds} lidar_link "
                  f"{-pi} {tau / self.RAYS} {self.MIN_M} {self.MAX_M} {self.RAYS} " +
                  " ".join(ranges))

    def close(self):
        if self.callback is not None:
            SimulationManager.deregister_callback(self.callback)
            self.callback = None
        self.sock.close()

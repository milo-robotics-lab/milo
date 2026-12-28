"""Isaac end of the wheel-target and encoder loopback streams."""

from math import atan2, isfinite, remainder, tau
import socket
import time

from isaacsim.core.simulation_manager import SimulationManager
from pxr import Gf, Usd, UsdGeom


class SimulatedWheels:
    TIMEOUT_NS = 250_000_000

    def __init__(self, stage, root, targets):
        self.stage = stage
        self.targets = targets
        self.wheels = [UsdGeom.Xformable(stage.GetPrimAtPath(root + "/" + side + "Wheel"))
                       for side in ("Left", "Right")]
        self.chassis = UsdGeom.Xformable(stage.GetPrimAtPath(root + "/Chassis"))
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(("127.0.0.1", 49001))
        self.sock.setblocking(False)
        self.applied = None
        self.reset()

    def reset(self):
        self.session = time.monotonic_ns()
        self.seconds = None
        self.sequence = 0
        self.angles = None
        self.total = [0., 0.]
        self.invalidate()

    def invalidate(self):
        self.samples = {}
        self.last_reply = 0
        self.last_sequence = 0
        self.last_input = 0
        self.armed = False
        self.apply(0, 0)

    def apply(self, left, right):
        if self.applied != (left, right):
            with Usd.EditContext(self.stage, self.stage.GetSessionLayer()):
                for target, value in zip(self.targets, (left, right)):
                    target.Set(value)
            self.applied = left, right

    def send(self, text, port):
        try:
            self.sock.sendto(text.encode("ascii"), ("127.0.0.1", port))
        except (BlockingIOError, ConnectionResetError):
            pass

    def update(self, timeline):
        # Timestamp all three feedback streams on the same physics clock.
        seconds = SimulationManager.get_simulation_time()
        if self.seconds is not None and (timeline.is_stopped() or seconds < self.seconds):
            self.reset()
        if not timeline.is_playing():
            self.invalidate()
            return "Paused"

        now = time.monotonic_ns()
        if self.last_reply and now - self.last_reply > self.TIMEOUT_NS:
            self.invalidate()
        while self.samples and now - next(iter(self.samples.values())) > self.TIMEOUT_NS:
            self.samples.pop(next(iter(self.samples)))
        self.measure(seconds)
        for _ in range(64):
            try:
                data = self.sock.recv(1024)
            except (BlockingIOError, ConnectionResetError):
                break
            try:
                tag, session, sequence, stamp, left, right = data.split()
                session, sequence, stamp = int(session), int(sequence), int(stamp)
                left, right = float(left), float(right)
            except ValueError:
                continue
            if tag != b"MW2" or not (isfinite(left) and isfinite(right)):
                continue
            if stamp == 0 and left == right == 0:
                self.invalidate()
                continue
            # Only accept replies to samples sent since the most recent pause,
            # reset or timeout. A neutral command must precede motion.
            if (session != self.session or sequence not in self.samples or
                    sequence < self.last_sequence or stamp < self.last_input):
                continue
            self.last_reply = self.samples[sequence]
            self.last_sequence = sequence
            self.last_input = stamp
            if left == right == 0:
                self.armed = True
            if self.armed:
                self.apply(left, right)
        if not self.last_reply:
            return "Waiting for SDL viewer"
        if not self.armed:
            return "Release drive keys in SDL"
        return "Drive in SDL viewer | WASD or arrows"

    def measure(self, seconds):
        if self.seconds == seconds:
            return
        # Joint rotation about local +Y, with the common body rotation removed.
        inverse = self.chassis.GetLocalTransformation().GetInverse()
        angles = []
        for wheel in self.wheels:
            relative = wheel.GetLocalTransformation() * inverse
            axis = relative.TransformDir(Gf.Vec3d(1, 0, 0))
            angles.append(atan2(-axis[2], axis[0]))
        if self.angles is not None:
            for i in range(2):
                self.total[i] += remainder(angles[i] - self.angles[i], tau)
        self.angles = angles
        self.seconds = seconds
        self.sequence += 1
        self.samples[self.sequence] = time.monotonic_ns()
        self.send(f"ME1 {self.session} {self.sequence} {seconds} {self.total[0]} {self.total[1]}", 49002)

    def close(self):
        self.invalidate()
        self.sock.close()

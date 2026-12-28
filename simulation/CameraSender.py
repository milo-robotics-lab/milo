"""Isaac Sim front RGB camera to the local Milo receiver."""

import socket
import struct
import time

import numpy as np
import omni.kit.app
import omni.replicator.core as rep
import omni.timeline
import omni.usd


class CameraSender:
    ADDRESS = ("127.0.0.1", 49000)
    CAMERA = "/World/Milo/Chassis/Camera"
    WIDTH, HEIGHT = 640, 480
    CHUNK = 57600
    HEADER = struct.Struct("!4sQH")

    def __init__(self):
        self.stage = omni.usd.get_context().get_stage()
        if not self.stage.GetPrimAtPath(self.CAMERA):
            raise RuntimeError("Open MiloScene.usda before starting the camera")
        self.timeline = omni.timeline.get_timeline_interface()
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.setblocking(False)
        self.product = rep.create.render_product(self.CAMERA, (self.WIDTH, self.HEIGHT),
                                                 force_new=True, name="MiloFront")
        self.rgb = rep.AnnotatorRegistry.get_annotator("rgb")
        self.rgb.attach([self.product])
        self.last = 0
        self.subscription = omni.kit.app.get_app().get_update_event_stream().create_subscription_to_pop(
            self.update, name="Milo localhost camera")

    def update(self, event):
        if omni.usd.get_context().get_stage() != self.stage:
            self.close()
            return
        now = time.monotonic_ns()
        if not self.timeline.is_playing() or now - self.last < 1_000_000_000 // 30:
            return
        self.last = now
        pixels = self.rgb.get_data()
        if pixels is None or pixels.shape not in ((480, 640, 4), (480, 640, 3)):
            return
        data = memoryview(np.ascontiguousarray(pixels[:, :, :3])).cast("B")
        for index, offset in enumerate(range(0, len(data), self.CHUNK)):
            packet = self.HEADER.pack(b"ML01", now, index) + data[offset:offset + self.CHUNK]
            try:
                self.sock.sendto(packet, self.ADDRESS)
            except (BlockingIOError, ConnectionResetError):
                # Drop the frame rather than stall simulation when the viewer is offline.
                break

    def close(self):
        if not self.subscription:
            return
        self.subscription = None
        self.sock.close()
        self.rgb.detach()
        self.product.destroy()


def start():
    previous = getattr(omni.usd, "_milo_sender", None)
    if previous:
        previous.close()
    omni.usd._milo_sender = CameraSender()


start()

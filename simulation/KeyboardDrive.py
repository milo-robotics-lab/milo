"""Launch with Isaac Sim's --exec option."""

import asyncio
import runpy
import time
from math import degrees
from pathlib import Path

import carb.input
import omni.appwindow
import omni.kit.app
import omni.timeline
import omni.ui as ui
import omni.usd
from omni.kit.viewport.utility import get_active_viewport
from omni.kit.viewport.utility.camera_state import ViewportCameraState

from pxr import Gf, Usd, UsdGeom, UsdPhysics

SPEED = 0.35  # m/s
TURN_RATE = 1.6  # rad/s
ROOT = "/World/Milo"
SCENE = Path(__file__).resolve().parents[1] / "build/simulation/MiloScene.usda"
CAMERA = ROOT + "/Chassis/Camera"



def add_landmarks(stage):
    """Give the plain floor visible reference points without changing collisions."""
    with Usd.EditContext(stage, stage.GetSessionLayer()):
        colors = [(0.95, 0.22, 0.03), (0.03, 0.38, 0.84),
                  (0.04, 0.55, 0.30), (0.60, 0.10, 0.48)]
        for side, color in enumerate(colors):
            path = f"/World/CameraMarkers/Side{side}"
            wall = UsdGeom.Xform.Define(stage, path)
            wall.AddRotateZOp().Set(90 * side)
            for i in range(9):
                height = 0.65 if i == 4 else 0.36
                marker = UsdGeom.Cube.Define(stage, f"{path}/Marker{i}")
                marker.CreateSizeAttr(1)
                marker.AddTranslateOp().Set((3.08, (i - 4) * 0.68, height / 2))
                marker.AddScaleOp().Set((0.15, 0.42, height))
                marker.CreateDisplayColorAttr([color if i % 2 == 0 else (0.12, 0.14, 0.18)])


class KeyboardDrive:
    keys = {"W": "W", "A": "A", "S": "S", "D": "D",
            "UP": "W", "LEFT": "A", "DOWN": "S", "RIGHT": "D"}

    def __init__(self, stage):
        self.stage = stage
        self.timeline = omni.timeline.get_timeline_interface()
        joints = [UsdPhysics.RevoluteJoint.Get(stage, ROOT + "/Joints/" + side + "Drive")
                  for side in ("Left", "Right")]
        self.targets = [UsdPhysics.DriveAPI.Get(j.GetPrim(), "angular").GetTargetVelocityAttr()
                        for j in joints]
        self.link = None
        if globals().get("BUS_DRIVE", False):
            adapter = runpy.run_path(str(Path(__file__).with_name("SimulatedWheels.py")))
            self.link = adapter["SimulatedWheels"](stage, ROOT, self.targets)
            sensors = runpy.run_path(str(Path(__file__).with_name("MiloSensors.py")))
            self.sensors = sensors["MiloSensors"](stage, ROOT, lambda: self.link.session)
        else:
            self.input = carb.input.acquire_input_interface()
            self.keyboard = omni.appwindow.get_default_app_window().get_keyboard()
            self.radius = stage.GetPrimAtPath(ROOT + "/LeftWheel/Contact").GetAttribute("radius").Get()
            self.half_track = abs(joints[0].GetLocalPos0Attr().Get()[1] -
                                  joints[1].GetLocalPos0Attr().Get()[1]) / 2
            self.previous = None
            self.command(0, 0)
        self.armed = False
        self.pending = []
        self.pulse = None
        self.until = 0
        self.viewport = ui.Workspace.get_window("Viewport")
        self.view = get_active_viewport()
        self.overhead = "/World/Room/Plan" if globals().get("ROOM") else self.view.camera_path
        panel_x = self.viewport.width + 55 if self.viewport and globals().get("ROOM") else 995
        self.panel = ui.Window("Milo Drive | Camera", width=380, height=176,
                               position_x=panel_x, position_y=100)
        with self.panel.frame:
            with ui.VStack(spacing=4):
                with ui.HStack(height=30, spacing=5):
                    ui.Button("Front camera", clicked_fn=lambda: self.show_view(CAMERA))
                    ui.Button("Overhead", clicked_fn=lambda: self.show_view(self.overhead))
                if self.link:
                    ui.Label("  Click the Milo camera window to drive | Space brakes", height=22)
                else:
                    with ui.HStack(height=32, spacing=4):
                        for label, key in (("Left", "A"), ("Forward", "W"), ("Back", "S"), ("Right", "D")):
                            ui.Button(label, clicked_fn=lambda k=key: self.nudge(k))
                        ui.Button("Stop", clicked_fn=self.brake)
                    ui.Label("  Hold WASD or arrows   |   Click to nudge   |   Space pauses", height=22)
                self.position = ui.Label("", height=20)
                self.status = ui.Label("  Click the viewport to drive", height=22)
        self.chassis = UsdGeom.Xformable(stage.GetPrimAtPath(ROOT + "/Chassis"))
        if not self.link:
            self.key_subscription = self.input.subscribe_to_keyboard_events(self.keyboard, self.on_key)
        self.subscription = omni.kit.app.get_app().get_update_event_stream().create_subscription_to_pop(
            self.update, name="Milo keyboard drive")

    def show_view(self, path):
        self.view.camera_path = path
        self.view.resolution = (960, 720) if str(path) == CAMERA else (1280, 720)
        if self.viewport:
            self.viewport.focus()

    def command(self, speed, yaw):
        if self.previous == (speed, yaw):
            return
        # Session opinions keep transient wheel commands out of the saved asset.
        with Usd.EditContext(self.stage, self.stage.GetSessionLayer()):
            for target, sign in zip(self.targets, (-1, 1)):
                target.Set(degrees((speed + sign * self.half_track * yaw) / self.radius))
        self.previous = (speed, yaw)

    def brake(self):
        self.pending.clear()
        self.pulse = None
        self.armed = False
        self.command(0, 0)

    def nudge(self, key):
        if self.timeline.is_playing():
            self.pulse = key
            self.until = time.monotonic() + 0.25

    def on_key(self, event):
        # Character events carry text rather than a KeyboardInput.
        if event.type != carb.input.KeyboardEventType.KEY_PRESS or not self.armed:
            return True
        key = getattr(event.input, "name", "")
        if key in self.keys:
            self.pending.append(key)
            self.pulse = None
        return True

    def update(self, event):
        if omni.usd.get_context().get_stage() != self.stage:
            self.close()
            return

        pose = self.chassis.GetLocalTransformation()
        x, y, _ = pose.ExtractTranslation()
        self.position.text = f"  Position    X {x:+.3f} m     Y {y:+.3f} m"
        if self.link:
            self.status.text = "  Bus | " + self.link.update(self.timeline)
            if self.timeline.is_playing() and self.link.seconds is not None:
                self.sensors.scan(self.link.seconds)
            return

        def down(key):
            return self.input.get_keyboard_value(self.keyboard, getattr(carb.input.KeyboardInput, key)) > 0

        held = {key for key in self.keys if down(key)}
        if not self.timeline.is_playing():
            self.armed = False
            message = "Press Play, then click the viewport"
        elif not self.panel.visible or not (self.panel.focused or (self.viewport and self.viewport.focused)):
            self.armed = False
            message = "Click the viewport to drive"
        elif down("SPACE") or any(down(side + mod) for side in ("LEFT_", "RIGHT_")
                                  for mod in ("CONTROL", "ALT", "SHIFT")):
            self.armed = False
            message = "Stopped"
        elif not self.armed and held:
            message = "Release keys to resume"
        else:
            self.armed = True
            # A press and release may both arrive between two rendered frames.
            if self.pending:
                self.pulse = self.keys[self.pending[-1]]
                self.until = time.monotonic() + 0.10
            self.pending.clear()
            active = {self.keys[key] for key in held}
            if self.pulse and time.monotonic() < self.until:
                active.add(self.pulse)
            forward = int("W" in active) - int("S" in active)
            turn = int("A" in active) - int("D" in active)
            self.command(forward * SPEED, turn * TURN_RATE)
            message = f"Ready     {forward * SPEED:+.2f} m/s     {turn * TURN_RATE:+.1f} rad/s"
        if not self.armed:
            self.brake()
        self.status.text = "  " + message

    def close(self):
        self.subscription = None
        if self.link:
            self.sensors.close()
            self.link.close()
        else:
            self.input.unsubscribe_to_keyboard_events(self.keyboard, self.key_subscription)
            if self.stage and all(self.targets):
                self.command(0, 0)
        self.panel.destroy()


async def start():
    context = omni.usd.get_context()
    stage = context.get_stage()
    if not stage or not stage.GetPrimAtPath(ROOT):
        ok, error = await context.open_stage_async(SCENE.as_posix())
        if not ok:
            raise RuntimeError(error)
        stage = context.get_stage()
    for _ in range(12):
        await omni.kit.app.get_app().next_update_async()
    previous = getattr(omni.usd, "_milo_drive", None)
    if previous:
        previous.close()
    viewport = get_active_viewport()
    if globals().get("ROOM"):
        with Usd.EditContext(stage, stage.GetSessionLayer()):
            ROOM(stage).build()
        viewport.camera_path = "/World/Room/Plan"
        viewport.resolution = (1280, 720)
    else:
        camera = ViewportCameraState(viewport.camera_path, viewport)
        camera.set_position_world(Gf.Vec3d(2.0, 1.8, 2.8), True)
        camera.set_target_world(Gf.Vec3d(0, 0, 0.1), True)
        if not stage.GetPrimAtPath("/World/CameraMarkers"):
            add_landmarks(stage)
        if globals().get("BUS_DRIVE"):
            with Usd.EditContext(stage, stage.GetSessionLayer()):
                for prim in Usd.PrimRange(stage.GetPrimAtPath("/World/CameraMarkers")):
                    if prim.IsA(UsdGeom.Cube):
                        UsdPhysics.CollisionAPI.Apply(prim)
    drive = KeyboardDrive(stage)
    omni.usd._milo_drive = drive
    runpy.run_path(str(Path(__file__).with_name("CameraSender.py")))
    if drive.link:
        drive.timeline.set_end_time(86400.0)
    drive.timeline.play()
    if drive.viewport:
        drive.viewport.focus()


asyncio.ensure_future(start())

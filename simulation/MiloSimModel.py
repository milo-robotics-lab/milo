"""Generate Milo.usda and a small Isaac Sim inspection scene with OpenUSD."""

from dataclasses import dataclass, fields
from math import hypot, isfinite, radians, tan
from pathlib import Path

import argparse
import json
import os
import sys

# Use the bundled USD libraries without starting the renderer on Windows.
if os.name == "nt" and "ISAAC_PATH" in os.environ:
    isaac = Path(os.environ["ISAAC_PATH"])
    usd = next((isaac / "extscache").glob("omni.usd.libs-*/pxr"), None)
    if usd:
        sys.path.insert(0, str(usd.parent))
        kit_libs = os.add_dll_directory(str(isaac / "kit"))
        usd_libs = os.add_dll_directory(str(usd.parent / "bin"))

from pxr import Gf, Usd, UsdGeom, UsdLux, UsdPhysics


@dataclass(frozen=True)
class Dimensions:
    # Metres and kilograms. +X forward, +Y left, +Z up.
    length: float = 0.40
    width: float = 0.30
    height: float = 0.085
    clearance: float = 0.09
    chassis_mass: float = 4.0
    rear_inset: float = 0.075
    wheel_radius: float = 0.065
    wheel_width: float = 0.035
    wheel_gap: float = 0.008
    wheel_mass: float = 0.22
    pivot_inset: float = 0.05
    caster_trail: float = 0.025
    caster_radius: float = 0.03
    caster_width: float = 0.022
    caster_mass: float = 0.08
    fork_mass: float = 0.10
    camera_height: float = 0.24
    camera_down_degrees: float = 10.0
    horizontal_fov_degrees: float = 75.0


CONFIG = Dimensions()
OUTPUT = Path(__file__).resolve().parents[1] / "build" / "simulation"
V = Gf.Vec3d
BLUE = (0.045, 0.24, 0.48)
DARK = (0.028, 0.037, 0.05)
METAL = (0.42, 0.49, 0.56)
ORANGE = (1.0, 0.34, 0.035)


def validate(d):
    for field in fields(d):
        value = getattr(d, field.name)
        if not isfinite(value) or (value <= 0 and field.name != "camera_down_degrees"):
            raise ValueError(f"Invalid {field.name}")
    if not 0 <= d.camera_down_degrees < 90 or d.horizontal_fov_degrees >= 180:
        raise ValueError("Check camera angles")
    if d.camera_height <= d.clearance + d.height + 0.02:
        raise ValueError("Raise the camera above the chassis")
    if d.clearance <= 2 * d.caster_radius + 0.012:
        raise ValueError("Allow space for the caster fork below the chassis")
    if not d.wheel_radius <= d.rear_inset < d.length / 2:
        raise ValueError("Place the drive axle in the rear half with room for the tires")
    sweep = hypot(d.caster_trail + d.caster_radius, d.caster_width / 2 + 0.012)
    if d.length / 2 - d.pivot_inset <= sweep or d.width / 2 <= sweep:
        raise ValueError("Allow room for the caster to swivel ahead of the chassis center")


def stage_for(root):
    stage = Usd.Stage.CreateInMemory()
    UsdGeom.SetStageUpAxis(stage, "Z")
    UsdGeom.SetStageMetersPerUnit(stage, 1)
    UsdPhysics.SetStageKilogramsPerUnit(stage, 1)
    stage.SetDefaultPrim(UsdGeom.Xform.Define(stage, root).GetPrim())
    return stage


def shape(stage, path, center, size, color, axis=None, collision=False):
    if axis:
        geom = UsdGeom.Cylinder.Define(stage, path)
        geom.CreateAxisAttr(axis)
        geom.CreateRadiusAttr(size[0])
        geom.CreateHeightAttr(size[1])
    else:
        geom = UsdGeom.Cube.Define(stage, path)
        geom.CreateSizeAttr(1)
    geom.AddTranslateOp().Set(center)
    if not axis:
        geom.AddScaleOp().Set(Gf.Vec3f(*size))
    geom.CreateDisplayColorAttr([color])
    if collision:
        UsdPhysics.CollisionAPI.Apply(geom.GetPrim())


def tire(stage, path, radius, width):
    shape(stage, path + "/Tire", V(0), (radius, width), DARK, "Y")
    # Approximate rolling contact on flat floors without cylinder edge jitter.
    contact = UsdGeom.Sphere.Define(stage, path + "/Contact")
    contact.CreateRadiusAttr(radius)
    contact.CreatePurposeAttr("guide")
    UsdPhysics.CollisionAPI.Apply(contact.GetPrim())


def body(stage, name, position, mass):
    node = UsdGeom.Xform.Define(stage, "/Milo/" + name)
    node.AddTranslateOp().Set(position)
    UsdPhysics.RigidBodyAPI.Apply(node.GetPrim())
    UsdPhysics.MassAPI.Apply(node.GetPrim()).CreateMassAttr(mass)
    return node


def hinge(stage, name, parent, child, axis, driven=False):
    joint = UsdPhysics.RevoluteJoint.Define(stage, "/Milo/Joints/" + name)
    joint.CreateAxisAttr(axis)
    joint.CreateBody0Rel().SetTargets([parent.GetPath()])
    joint.CreateBody1Rel().SetTargets([child.GetPath()])
    # All body frames start aligned. The child origin is the joint pivot.
    offset = child.GetLocalTransformation().ExtractTranslation() - parent.GetLocalTransformation().ExtractTranslation()
    joint.CreateLocalPos0Attr(Gf.Vec3f(offset))
    joint.CreateLocalPos1Attr(Gf.Vec3f(0))
    if driven:
        drive = UsdPhysics.DriveAPI.Apply(joint.GetPrim(), "angular")
        drive.CreateDampingAttr(1.0)
        drive.CreateStiffnessAttr(0.0)
        drive.CreateMaxForceAttr(2.0)
        drive.CreateTargetVelocityAttr(0.0)


def build_robot(d):
    validate(d)
    stage = stage_for("/Milo")
    UsdPhysics.ArticulationRootAPI.Apply(stage.GetDefaultPrim())
    UsdGeom.Scope.Define(stage, "/Milo/Joints")
    top = d.clearance + d.height
    base = body(stage, "Chassis", V(0, 0, top - d.height / 2), d.chassis_mass)
    path = str(base.GetPath())
    shape(stage, path + "/Shell", V(0), (d.length, d.width, d.height), BLUE, collision=True)
    shape(stage, path + "/Deck", V(0, 0, d.height / 2 + 0.002),
          (d.length * 0.96, d.width * 0.96, 0.004), DARK)

    for side, sign in (("Left", 1), ("Right", -1)):
        x = d.rear_inset - d.length / 2
        y = sign * (d.width / 2 + d.wheel_gap + d.wheel_width / 2)
        axle_z = d.wheel_radius - top + d.height / 2
        mount_y = sign * (d.width / 2 - 0.015)
        shape(stage, path + "/" + side + "Motor", V(x, mount_y, axle_z / 2),
              (0.045, 0.03, abs(axle_z) + 0.024), METAL)
        shape(stage, path + "/" + side + "Axle", V(x, (mount_y + y) / 2, axle_z),
              (0.008, abs(y - mount_y)), METAL, "Y")
        wheel = body(stage, side + "Wheel", V(x, y, d.wheel_radius), d.wheel_mass)
        rim = str(wheel.GetPath())
        tire(stage, rim, d.wheel_radius, d.wheel_width)
        shape(stage, rim + "/Hub", V(0), (0.55 * d.wheel_radius, d.wheel_width + 0.004), METAL, "Y")
        shape(stage, rim + "/Marker", V(0, sign * (d.wheel_width / 2 + 0.003), d.wheel_radius * 0.25),
              (0.008, 0.003, d.wheel_radius * 0.45), ORANGE)
        hinge(stage, side + "Drive", base, wheel, "Y", True)

    pivot = V(d.length / 2 - d.pivot_inset, 0, d.clearance)
    fork = body(stage, "Fork", pivot, d.fork_mass)
    hinge(stage, "Swivel", base, fork, "Z")
    shape(stage, "/Milo/Fork/Bridge", V(-d.caster_trail / 2, 0, -0.005),
          (d.caster_trail + 0.016, d.caster_width + 0.024, 0.01), METAL, collision=True)
    span = d.clearance - d.caster_radius
    for side, sign in (("Left", 1), ("Right", -1)):
        shape(stage, "/Milo/Fork/" + side, V(-d.caster_trail, sign * (d.caster_width / 2 + 0.008), -span / 2),
              (0.012, 0.008, span), METAL, collision=True)
    caster = body(stage, "Caster", pivot + V(-d.caster_trail, 0, -span), d.caster_mass)
    tire(stage, "/Milo/Caster", d.caster_radius, d.caster_width)
    hinge(stage, "CasterRoll", fork, caster, "Y")

    # Camera hardware is visual only. Its mass is included in the chassis.
    x = d.length / 2 - 0.02
    z = d.camera_height - top + d.height / 2
    shape(stage, path + "/Mount", V(x, 0, (z + d.height / 2) / 2),
          (0.018, 0.022, d.camera_height - top), METAL)
    shape(stage, path + "/Webcam", V(x, 0, z), (0.04, 0.075, 0.04), DARK)
    shape(stage, path + "/Lens", V(x + 0.022, 0, z), (0.014, 0.006), ORANGE, "X")
    camera = UsdGeom.Camera.Define(stage, path + "/Camera")
    camera.AddTranslateOp().Set(V(x + 0.026, 0, z))
    # USD cameras look down local -Z with +Y up.
    camera.AddRotateXYZOp().Set(Gf.Vec3f(90 - d.camera_down_degrees, 0, -90))
    camera.CreateHorizontalApertureAttr(20)
    camera.CreateVerticalApertureAttr(15)

    camera.CreateFocalLengthAttr(10 / tan(radians(d.horizontal_fov_degrees / 2)))
    camera.CreateClippingRangeAttr((0.01, 100))
    return stage


def write_frames(robot):
    """Measure the generated USD at rest, before the simulator starts moving it."""
    def position(part):
        prim = robot.GetPrimAtPath("/Milo/" + part)
        return UsdGeom.Xformable(prim).GetLocalTransformation().ExtractTranslation()

    mounts = json.loads(Path(__file__).with_name("SensorMounts.json").read_text(encoding="utf-8"))
    axle = (position("LeftWheel") + position("RightWheel")) * .5
    chassis = position("Chassis") - axle
    front = robot.GetPrimAtPath("/Milo/Chassis/Shell").GetAttribute("xformOp:scale").Get()[0] / 2
    camera = robot.GetPrimAtPath("/Milo/Chassis/Camera")
    # USD looks along -Z. camera_link uses +X forward with positive pitch down.
    pitch = 90 - camera.GetAttribute("xformOp:rotateXYZ").Get()[0]

    def pose(offset, pitch_deg=0):
        return {"xyz_m": [round(v, 8) for v in offset], "rpy_deg": [0, pitch_deg, 0]}

    frames = {
        "chassis_link": pose(chassis),
        "front_bumper_link": pose(chassis + V(front, 0, 0)),
        "imu_link": pose(chassis + V(*mounts["imu_xyz_m"])),
        "lidar_link": pose(chassis + V(0, 0, mounts["lidar_z_m"])),
        "camera_link": pose(chassis + position("Chassis/Camera"), pitch),
    }
    path = OUTPUT / "TfFrames.json"
    path.write_text(json.dumps(frames, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    print(path)


def main():
    robot = build_robot(CONFIG)
    OUTPUT.mkdir(parents=True, exist_ok=True)
    robot.GetRootLayer().Export(str(OUTPUT / "Milo.usda"))
    scene = stage_for("/World")
    UsdPhysics.Scene.Define(scene, "/World/Physics")
    shape(scene, "/World/Floor", V(0, 0, -0.025), (6, 6, 0.05), (0.29, 0.32, 0.36), collision=True)
    UsdLux.DomeLight.Define(scene, "/World/Sky").CreateIntensityAttr(450)
    sun = UsdLux.DistantLight.Define(scene, "/World/Sun")
    sun.CreateIntensityAttr(2200)
    sun.AddRotateXYZOp().Set(Gf.Vec3f(30, -35, 20))
    scene_path = str(OUTPUT / "MiloScene.usda")
    scene.GetRootLayer().Export(scene_path)
    scene = Usd.Stage.Open(scene_path)
    scene.DefinePrim("/World/Milo").GetReferences().AddReference("./Milo.usda")
    scene.GetRootLayer().Save()
    track = CONFIG.width + 2 * CONFIG.wheel_gap + CONFIG.wheel_width
    (OUTPUT / "WheelGeometry.txt").write_text(f"{CONFIG.wheel_radius} {track}\n", encoding="ascii")
    write_frames(robot)
    print(scene_path)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--frames-only", action="store_true",
                        help="Generate TF from the existing Milo.usda without replacing either USD file")
    if parser.parse_args().frames_only:
        write_frames(Usd.Stage.Open(str(OUTPUT / "Milo.usda")))
    else:
        main()

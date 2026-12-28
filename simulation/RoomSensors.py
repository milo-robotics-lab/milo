"""Start Milo's camera, IMU and LiDAR in the furnished Isaac scene."""

import asyncio
from pathlib import Path
import runpy
import time

import omni.kit.app
import omni.timeline
import omni.usd
from isaacsim.core.simulation_manager import SimulationManager
from omni.kit.viewport.utility import get_active_viewport
from pxr import Usd


async def start():
    context = omni.usd.get_context()
    scene = Path(__file__).resolve().parents[1] / "build/simulation/MiloScene.usda"
    ok, error = await context.open_stage_async(scene.as_posix())
    if not ok:
        raise RuntimeError(error)
    stage = context.get_stage()
    app = omni.kit.app.get_app()
    for _ in range(12):
        await app.next_update_async()
    room = runpy.run_path(str(Path(__file__).with_name("MiloRoom.py")))
    with Usd.EditContext(stage, stage.GetSessionLayer()):
        room["MiloRoom"](stage).build()
    get_active_viewport().camera_path = "/World/Room/Plan"
    session = time.monotonic_ns()
    module = runpy.run_path(str(Path(__file__).with_name("MiloSensors.py")))
    sensors = module["MiloSensors"](stage, "/World/Milo", lambda: session)
    try:
        runpy.run_path(str(Path(__file__).with_name("CameraSender.py")))
        timeline = omni.timeline.get_timeline_interface()
        timeline.set_end_time(86400.)
        timeline.play()
        previous = 0.
        while context.get_stage() == stage:
            await app.next_update_async()
            if timeline.is_playing():
                seconds = SimulationManager.get_simulation_time()
                if seconds < previous:
                    session = time.monotonic_ns()
                sensors.scan(seconds)
                previous = seconds
    finally:
        sensors.close()


asyncio.ensure_future(start())

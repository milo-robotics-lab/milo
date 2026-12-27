"""Launch with Isaac Sim --exec to drive through the C++ Milo application."""

from pathlib import Path
import runpy

runpy.run_path(str(Path(__file__).with_name("KeyboardDrive.py")), init_globals={"BUS_DRIVE": True})

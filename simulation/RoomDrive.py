"""Launch the furnished LiDAR course with the normal BusDrive controls."""

from pathlib import Path
import runpy

room = runpy.run_path(str(Path(__file__).with_name("MiloRoom.py")))
runpy.run_path(str(Path(__file__).with_name("KeyboardDrive.py")),
               init_globals={"BUS_DRIVE": True, "ROOM": room["MiloRoom"]})

"""Bridge Windows and WSL loopback sockets through wsl.exe's standard input."""

from pathlib import Path
from contextlib import ExitStack
import socket
import subprocess
import sys

OPTIONS = sys.argv[1:]
if OPTIONS not in ([], ["--rviz"]):
    sys.exit("Usage: WslEnvironmentLauncher.py [--rviz]")

ADDRESS = ("127.0.0.1", 49000)
SIZE = 57614


def windows():
    with ExitStack() as resources:
        source = resources.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
        source.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4194304)
        source.bind(ADDRESS)
        source.settimeout(0.25)
        relay = resources.enter_context(subprocess.Popen(
            [sys.executable, str(Path(__file__).with_name("WslSensorRelay.py"))]))
        resources.callback(lambda: relay.terminate() if relay.poll() is None else None)
        with subprocess.Popen(["wsl.exe", "--", "python3", "simulation/WslEnvironmentLauncher.py", *OPTIONS],
                              cwd=Path(__file__).resolve().parents[1], stdin=subprocess.PIPE) as child:
            while child.poll() is None:
                if relay.poll() is not None:
                    child.stdin.close()
                    raise RuntimeError("Sensor relay stopped")
                try:
                    packet = source.recv(65535)
                except socket.timeout:
                    continue
                if len(packet) == SIZE and packet.startswith(b"ML01"):
                    try:
                        child.stdin.write(packet)
                        child.stdin.flush()
                    except BrokenPipeError:
                        # The viewer can close while a frame is in flight.
                        return child.wait()
            return child.returncode


def linux():
    import select
    import signal
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as target:
        command = ["bash", "-c", "source /opt/ros/jazzy/setup.bash && "
                   "export ROS_AUTOMATIC_DISCOVERY_RANGE=LOCALHOST && "
                   "exec ros2 launch ros2/launch/Milo.launch.py \"$@\"",
                   "milo", "rviz:=true" if "--rviz" in OPTIONS else "rviz:=false"]
        with subprocess.Popen(command, stdin=subprocess.DEVNULL) as viewer:
            while viewer.poll() is None:
                if not select.select([sys.stdin.buffer], [], [], 0.25)[0]:
                    continue
                packet = sys.stdin.buffer.read(SIZE)
                if len(packet) != SIZE:
                    # Let ROS Launch stop the viewer and the static broadcaster.
                    viewer.send_signal(signal.SIGINT)
                    break
                target.sendto(packet, ADDRESS)
            return viewer.wait()


if __name__ == "__main__":
    sys.exit(windows() if sys.platform == "win32" else linux())

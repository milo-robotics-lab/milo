"""Low-volume drive relay, separate from the camera pipe so video cannot queue commands."""

from contextlib import ExitStack
from pathlib import Path
import select
import socket
import subprocess
import sys
import threading

HOST = "127.0.0.1"
FEEDBACK = {b"ME1": 49002, b"MI1": 49004, b"LS1": 49005}


def udp_socket():
    return socket.socket(socket.AF_INET, socket.SOCK_DGRAM)


def forward_packets(sources, stream):
    while True:
        for source in select.select(sources, [], [])[0]:
            packet = source.recv(65535)
            if packet.startswith(sources[source] + b" ") and b"\n" not in packet and b"\r" not in packet:
                stream.write(packet + b"\n")
                stream.flush()


def linux():
    with udp_socket() as sock, udp_socket() as target:
        sock.bind((HOST, 49001))
        threading.Thread(target=forward_packets, args=({sock: b"MW2"}, sys.stdout.buffer), daemon=True).start()
        for line in sys.stdin.buffer:
            port = FEEDBACK.get(line[:3])
            if port:
                target.sendto(line.rstrip(), (HOST, port))


def windows():
    with ExitStack() as resources, udp_socket() as target:
        sources = {}
        for tag, port in FEEDBACK.items():
            sock = resources.enter_context(udp_socket())
            sock.bind((HOST, port))
            sources[sock] = tag
        with subprocess.Popen(["wsl.exe", "--", "python3", "simulation/WslDriveRelay.py"],
                              cwd=Path(__file__).resolve().parents[1],
                              stdin=subprocess.PIPE, stdout=subprocess.PIPE) as child:
            threading.Thread(target=forward_packets, args=(sources, child.stdin), daemon=True).start()
            for line in child.stdout:
                if line.startswith(b"MW2 "):
                    target.sendto(line.rstrip(), (HOST, 49001))
            return child.wait()


if __name__ == "__main__":
    sys.exit(windows() if sys.platform == "win32" else linux())

"""Relay sensor packets separately from the camera stream."""

from contextlib import ExitStack
from pathlib import Path
import select
import socket
import subprocess
import sys

HOST = "127.0.0.1"
FEEDBACK = {b"MI1": 49004, b"LS1": 49005}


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
    with udp_socket() as target:
        for line in sys.stdin.buffer:
            port = FEEDBACK.get(line[:3])
            if port:
                target.sendto(line.rstrip(), (HOST, port))


def windows():
    with ExitStack() as resources:
        sources = {}
        for tag, port in FEEDBACK.items():
            sock = resources.enter_context(udp_socket())
            sock.bind((HOST, port))
            sources[sock] = tag
        with subprocess.Popen(["wsl.exe", "--", "python3", "simulation/WslSensorRelay.py"],
                              cwd=Path(__file__).resolve().parents[1],
                              stdin=subprocess.PIPE) as child:
            try:
                forward_packets(sources, child.stdin)
            except BrokenPipeError:
                return child.wait()


if __name__ == "__main__":
    sys.exit(windows() if sys.platform == "win32" else linux())

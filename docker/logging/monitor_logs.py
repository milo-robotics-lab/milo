#!/usr/bin/env python3
"""Collect once all Compose application containers have stopped."""
import argparse
import json
from pathlib import Path
import signal
import subprocess
import sys
import time

from collect_logs import application_containers, compose_config

COLLECT = Path(__file__).with_name("collect_logs.py")
stop_requested = False
child = None


def terminate(_sig, _frame):
    global stop_requested
    stop_requested = True
    if child is not None and child.poll() is None:
        child.terminate()


def all_stopped(project, services):
    containers = application_containers(project, services)
    # Do not accidentally collect before all services have been created.
    present = {c["Config"]["Labels"]["com.docker.compose.service"] for c in containers}
    if present != services:
        return False
    # Recreating/deleting or Docker's restart backoff must not count as done.
    return all(c["State"]["Status"] == "exited" and
               not c["State"].get("Restarting", False)
               for c in containers)


def run_collection(args, reason):
    cmd = [sys.executable, str(COLLECT),
           "--compose", str(args.compose),
           "--output", str(args.output), "--reason", reason]
    if args.env_file:
        cmd.extend(["--env-file", str(args.env_file)])
    subprocess.run(cmd, check=True)


def main():
    global child
    parser = argparse.ArgumentParser()
    parser.add_argument("--compose", type=Path, required=True)
    parser.add_argument("--env-file", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--ready-file", type=Path, required=True)
    args = parser.parse_args()

    signal.signal(signal.SIGTERM, terminate)
    signal.signal(signal.SIGINT, terminate)
    config = compose_config(args.compose, args.env_file)
    project = config["name"]
    services = set(config["services"]) - {"milo-monitor"}
    if not services:
        print("No application services in Compose", file=sys.stderr)
        return 1

    # Replay recent events to close the snapshot-to-subscription gap.
    since = str(time.time_ns() - 1_000_000_000)

    # On monitor restart, recover only if every application is already stopped.
    # Event replay below also covers stops missed during monitor downtime.
    if all_stopped(project, services):
        run_collection(args, "recovery")

    args.ready_file.parent.mkdir(parents=True, exist_ok=True)
    command = ["docker", "events", "--since", since,
               "--filter", "type=container",
               "--filter", f"label=com.docker.compose.project={project}",
               "--format", "{{json .}}"]
    try:
        child = subprocess.Popen(command, stdout=subprocess.PIPE,
                                 stderr=subprocess.PIPE, text=True, bufsize=1)
        args.ready_file.touch()
        assert child.stdout is not None
        for line in child.stdout:
            if stop_requested:
                break
            try:
                event = json.loads(line)
                service = (event.get("Actor", {}).get("Attributes") or {}).get("com.docker.compose.service")
                if service not in services:
                    continue
                action = event.get("Action", event.get("status"))
                if action not in ("die", "stop"):
                    continue
                if all_stopped(project, services):
                    run_collection(args, "all-stopped")
            except (ValueError, KeyError, OSError, subprocess.CalledProcessError) as exc:
                print(f"Monitor event error: {exc}", file=sys.stderr, flush=True)
        # Non-zero on unexpected docker events disconnect -> Compose restarts monitor.
        if not stop_requested:
            return 1
    finally:
        args.ready_file.unlink(missing_ok=True)
        if child is not None:
            if child.poll() is None:
                child.terminate()
            child.wait()
            child = None
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as exc:
        print(f"Monitor failure: {exc}", file=sys.stderr, flush=True)
        sys.exit(1)

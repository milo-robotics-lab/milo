#!/usr/bin/env python3
"""Create one atomic log snapshot per MILO start session; keep latest as milo.log.

Docker retains per-container output.  Each session uses a persisted start timestamp
and ID, so repeated collections update the SAME run rather than merging log lines.
"""
import argparse
from datetime import datetime, timezone
import fcntl
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

STAMP = re.compile(r"^(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d+)?(?:Z|[+-]\d\d:\d\d))\s(.*)$")


def docker(*args):
    return subprocess.run(["docker", *map(str, args)], check=True,
                          capture_output=True, text=True)


def compose_config(compose, env_file):
    cmd = ["compose"]
    if env_file:
        cmd.extend(["--env-file", str(env_file)])
    cmd.extend(["-f", str(compose), "config", "--format", "json"])
    return json.loads(docker(*cmd).stdout)


def application_containers(project, services):
    ids = docker("ps", "-aq", "--filter", f"label=com.docker.compose.project={project}").stdout.splitlines()
    if not ids:
        return []
    inspected = json.loads(docker("inspect", *ids).stdout)
    return sorted(
        (c for c in inspected if
         (c.get("Config", {}).get("Labels") or {}).get("com.docker.compose.service") in services),
        key=lambda c: (c["Created"], c["Id"]),
    )


def timestamp_key(stamp):
    match = re.fullmatch(r"(.{19})(?:\.(\d+))?(Z|[+-]\d\d:\d\d)", stamp)
    if not match:
        raise ValueError(f"Invalid Docker timestamp: {stamp}")
    instant = datetime.fromisoformat(match[1] + ("+00:00" if match[3] == "Z" else match[3]))
    return instant.astimezone(timezone.utc), (match[2] or "").ljust(9, "0")[:9]


def atomic_write(path, content):
    fd, temp_name = tempfile.mkstemp(prefix=".milo-", dir=path.parent)
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as out:
            out.write(content)
            out.flush()
            os.fsync(out.fileno())
        os.replace(temp_name, path)
    finally:
        if os.path.exists(temp_name):
            os.unlink(temp_name)


def collect(args):
    args.output.parent.mkdir(parents=True, exist_ok=True)
    session_file = args.output.parent / ".session.json"
    lock_path = args.output.parent / ".collect.lock"
    with lock_path.open("a+b") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        if not session_file.is_file():
            print("No session yet; nothing to collect", flush=True)
            return 0
        session = json.loads(session_file.read_text(encoding="utf-8"))
        session_id = session["id"]
        since = session["started_at"]
        # A filename derived from the recorded session, not from collection time.
        archive = args.output.parent / f"milo_{session['file_tag']}_{session_id}.log"
        config = compose_config(args.compose, args.env_file)
        services = set(config["services"]) - {"milo-monitor"}
        containers = application_containers(config["name"], services)
        if args.require_stopped:
            present = {(c["Config"].get("Labels") or {}).get("com.docker.compose.service")
                       for c in containers}
            if present != services or any(c["State"]["Status"] != "exited" for c in containers):
                print("Not all application services are exited; skip", flush=True)
                return 0

        records = []
        for c in containers:
            service = c["Config"]["Labels"]["com.docker.compose.service"]
            result = docker("logs", "--timestamps", "--since", since, c["Id"])
            for stream in (result.stdout, result.stderr):
                for index, line in enumerate(stream.splitlines()):
                    match = STAMP.match(line)
                    if not match:
                        if line.strip():
                            raise ValueError(f"Unexpected docker log for {service}: {line[:120]}")
                        continue
                    stamp, message = match.groups()
                    records.append((timestamp_key(stamp), service, c["Id"], index, stamp, message))
        records.sort(key=lambda r: (r[0], r[1], r[2], r[3]))
        payload = "".join(f"[{stamp}] [{service}] {message}\n"
                          for _, service, _, _, stamp, message in records)
        # No merge/Counter: all retained lines since the session start form one snapshot.
        # Re-running replaces the same archive + latest with the refreshed snapshot.
        atomic_write(archive, payload)
        atomic_write(args.output, payload)
        print(f"Session {session_id}: {len(records)} lines ({args.reason}) -> {archive.name}", flush=True)
        return 0


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--compose", required=True, type=Path)
    parser.add_argument("--env-file", type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--reason", default="manual")
    parser.add_argument("--require-stopped", action="store_true")
    args = parser.parse_args()
    try:
        return collect(args)
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as exc:
        print(f"Log collection failed: {exc}", file=sys.stderr, flush=True)
        return 1


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Monitor Compose application exits on the Docker host; collect snapshots."""
import argparse
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import time

COLLECT = Path(__file__).with_name('collect_logs.py')
stop = False
child = None


def terminate(sig, frame):
    global stop
    stop = True
    if child and child.poll() is None:
        child.terminate()


def main():
    global child
    parser = argparse.ArgumentParser()
    parser.add_argument('--compose', type=Path, required=True)
    parser.add_argument('--env-file', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--ready-file', type=Path, required=True)
    args = parser.parse_args()
    signal.signal(signal.SIGTERM, terminate)
    signal.signal(signal.SIGINT, terminate)
    dc = ['docker', 'compose']
    if args.env_file:
        dc += ['--env-file', str(args.env_file)]
    dc += ['-f', str(args.compose)]
    result = subprocess.run(
        dc + ['config', '--format', 'json'],
        capture_output=True,
        text=True,
        check=True,
    )
    config = json.loads(result.stdout)
    project = config['name']
    services = set(config['services']) - {'milo-monitor'}
    
    cmd = [
        sys.executable, str(COLLECT),
        '--compose', str(args.compose),
        '--output', str(args.output),
        '--reason', 'recovery',
    ]

    if args.env_file:
        cmd += ['--env-file', str(args.env_file)]

    subprocess.run(cmd, check=True)

    since = int(time.time()) - 10
    seen = set()
    args.ready_file.parent.mkdir(parents=True, exist_ok=True)
    try:
        while not stop:
            command = ['docker', 'events', '--since', str(since),
                       '--filter', 'type=container', '--filter', 'event=die',
                       '--filter', f'label=com.docker.compose.project={project}',
                       '--format', '{{json .}}']
            child = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                                     text=True, bufsize=1)
            args.ready_file.touch()
            for line in child.stdout:
                if stop:
                    break
                try:
                    event = json.loads(line)
                    attrs = event.get('Actor', {}).get('Attributes', {})
                    if attrs.get('com.docker.compose.service') not in services:
                        continue
                    event_id = (event.get('timeNano'), event.get('id') or event.get('Actor', {}).get('ID'))
                    if event_id in seen:
                        continue
                    seen.add(event_id)
                    since = max(since, int(event.get('time', since)))
                    cmd = [sys.executable, str(COLLECT), '--compose', str(args.compose),
                           '--output', str(args.output), '--reason', 'exit']
                    if args.env_file:
                        cmd += ['--env-file', str(args.env_file)]
                    subprocess.run(cmd, check=False)
                except (ValueError, KeyError, OSError) as exc:
                    print(f'Monitor event error: {exc}', file=sys.stderr, flush=True)
            if child.poll() is None:
                child.terminate()
            child.wait()
            child = None
            if not stop:
                time.sleep(2)
    finally:
        args.ready_file.unlink(missing_ok=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())

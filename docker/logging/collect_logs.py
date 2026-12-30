#!/usr/bin/env python3
"""Snapshot retained Docker Compose logs into one sorted file (host-side)."""
import argparse
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import uuid

STAMP = re.compile(r'^(\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d+)?(?:Z|[+-]\d\d:\d\d))\s(.*)$')


def run_compose(compose, env_file, *args):
    cmd = ['docker', 'compose']
    if env_file:
        cmd += ['--env-file', str(env_file)]
    cmd += ['-f', str(compose), *args]
    return subprocess.run(cmd, capture_output=True, text=True)


def time_key(stamp):
    main, frac, tz = re.match(r'^(.{19})(?:\.(\d+))?(Z|[+-]\d\d:\d\d)$', stamp).groups()
    instant = datetime.fromisoformat(main + (tz if tz != 'Z' else '+00:00'))
    return (instant.astimezone(timezone.utc), (frac or '').ljust(9, '0')[:9])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--compose', type=Path, required=True)
    ap.add_argument('--env-file', type=Path)
    ap.add_argument('--output', type=Path, required=True)
    ap.add_argument('--reason', default='manual')
    args = ap.parse_args()
    services_result = run_compose(args.compose, args.env_file, 'config', '--services')
    if services_result.returncode:
        print(services_result.stderr, file=sys.stderr)
        return 1
    services = services_result.stdout.split()
    records = []
    for service in services:
        result = run_compose(args.compose, args.env_file, 'logs', '--timestamps', '--no-color', '--no-log-prefix', service)
        if result.returncode:
            print(f'{service}: {result.stderr}', file=sys.stderr)
            return 1
        for line in result.stdout.splitlines():
            match = STAMP.match(line)
            if match:
                stamp, msg = match.groups()
                records.append([time_key(stamp), stamp, service, msg])
            elif records and records[-1][2] == service:
                records[-1][3] += '\n' + line
            elif line.strip():
                print(f'Unrecognized log line from {service}: {line[:100]}', file=sys.stderr)
                return 1
    if not records:
        print('No existing Docker logs; retaining previous archive')
        return 0
    records.sort(key=lambda r: (r[0], r[2]))
    payload = ''.join(f'[{stamp}] [{service}] {message}\n' for _, stamp, service, message in records)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    # Keep a separate archive before a later container recreation replaces source logs.
    if args.reason in ('recovery', 'shutdown'):
        archived = args.output.with_name(
            f'milo-{datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")}-{args.reason}-{uuid.uuid4().hex[:8]}.log'
        )
        archived.write_text(payload, encoding='utf-8')
    fd, tmp = tempfile.mkstemp(prefix='.milo-', dir=args.output.parent)
    try:
        with os.fdopen(fd, 'w', encoding='utf-8') as f:
            f.write(payload)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp, args.output)
    finally:
        if os.path.exists(tmp):
            os.unlink(tmp)
    print(f'Collected {len(records)} records to {args.output} ({args.reason})')
    return 0


if __name__ == '__main__':
    sys.exit(main())

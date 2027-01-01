# MILO Compose development and production startup

Run from the project root:

- Development: `bash docker/dev/manage.sh start`
- Production: `bash docker/production/manage.sh start`
- Stop with the matching `manage.sh stop`.
- Inspect stopped containers using `manage.sh status` and saved logs under `logs/dev/milo.log` or `logs/production/milo.log`.

Development: copy `docker/dev/.env.example` to `docker/dev/.env` and set the **actual MILO startup commands**. The example paths are placeholders and may not exist. The example assumes a production-like app process as PID 1 rather than `sleep infinity`. Production similarly needs real images and startup commands defined in `docker/production/.env` before it can run.

The monitor is a host process automatically started alongside the services and observes Docker `die` events. Docker's `local` driver retains per-container logs independently; upon an exit event, the collector snapshots all available container logs in timestamp order into one file. On restart, existing logs are recovered before `up` potentially recreates containers. There is no strict global causal order; Docker timestamps are collection times, and old logs can disappear due to rotation or removal.

The monitor launched by `manage.sh` is intentionally a development / manual deployment convenience, NOT a crash-proof daemon. For unattended Jetson production, use systemd with `Restart=always` and boot-time recovery/start. Do not run a second old `monitor_logs.py` systemd service concurrently. The monitor needs host Docker access. A sudden host crash can interrupt collection; execute `manage.sh start` after reboot to recover logs.

`manage.sh down` is provided only in Dev, and it snapshots logs before removal. The production manager intentionally has no `down` operation.

Note: If `compose.dev.yaml` is also used for disposable Logger tests, tests must not share the same Compose project name as running development containers. Use a test-specific `-p` project and command overrides, or keep the existing isolated test script.

#!/usr/bin/env bash
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
MODE="${1:-}"
ACTION="${2:-}"
case "$MODE" in
  dev) DIR="$HERE/dev"; COMPOSE="$DIR/compose.dev.yaml" ;;
  production) DIR="$HERE/production"; COMPOSE="$DIR/compose.prod.yaml" ;;
  *) echo "Usage: $0 {dev|production} {start|stop|restart|recover|shell|status|logs|config|down} [service]" >&2; exit 2 ;;
esac

ENV_FILE="$DIR/config.env"
[[ -f "$ENV_FILE" ]] || { echo "Missing $ENV_FILE" >&2; exit 1; }
DC=(docker compose --env-file "$ENV_FILE" -f "$COMPOSE")
OUTPUT="$ROOT/logs/$MODE/milo.log"
STATE_DIR="$ROOT/logs/$MODE"
COLLECT_CMD=(python3 "$HERE/logging/collect_logs.py" --compose "$COMPOSE" --env-file "$ENV_FILE" --output "$OUTPUT")

APP_SERVICES=()
while IFS= read -r service; do
  [[ "$service" == "milo-monitor" ]] && continue
  [[ -n "$service" ]] && APP_SERVICES+=("$service")
done < <("${DC[@]}" config --services)
[[ ${#APP_SERVICES[@]} -gt 0 ]] || { echo "No application services" >&2; exit 1; }

start_monitor() { "${DC[@]}" up -d --no-build milo-monitor; }
stop_monitor() { "${DC[@]}" stop milo-monitor; }

start_session() {
  mkdir -p "$STATE_DIR"
  # Python is available on the host because manage.sh already uses it to collect.
  python3 - "$STATE_DIR/.session.json" <<'PY'
import datetime, json, os, pathlib, sys, tempfile, uuid
path = pathlib.Path(sys.argv[1])
now = datetime.datetime.now(datetime.timezone.utc)
session = {
    "id": uuid.uuid4().hex[:12],
    "started_at": now.isoformat(timespec="microseconds").replace("+00:00", "Z"),
    "file_tag": now.strftime("%Y%m%d_%H%M%S"),
}
fd, tmp = tempfile.mkstemp(prefix=".session-", dir=path.parent)
try:
    with os.fdopen(fd, "w") as f:
        json.dump(session, f)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, path)
finally:
    if os.path.exists(tmp):
        os.unlink(tmp)
print(f"Started MILO session {session['id']}")
PY
  # The previous session is safely archived before this function is called.
  : > "$OUTPUT"
}

any_app_running() {
  local active
  active="$("${DC[@]}" ps -q --status running "${APP_SERVICES[@]}")"
  [[ -n "$active" ]] && return 0
  active="$("${DC[@]}" ps -q --status restarting "${APP_SERVICES[@]}")"
  [[ -n "$active" ]]
}

stop_apps_and_collect() {
  "${DC[@]}" stop "${APP_SERVICES[@]}"
  # Stop monitor before host snapshot, so two writers cannot race at shutdown.
  stop_monitor
  "${COLLECT_CMD[@]}" --reason shutdown --require-stopped
}

case "$ACTION" in
  start)
    # Calling start again while apps are running must not rotate the session.
    if ! any_app_running; then
      "${COLLECT_CMD[@]}" --reason recovery --require-stopped
      if [[ "$MODE" == "dev" ]]; then "${DC[@]}" build; fi
      start_session
    fi
    start_monitor
    "${DC[@]}" up -d --no-build --no-recreate "${APP_SERVICES[@]}"
    ;;
  stop)
    stop_apps_and_collect
    ;;
  restart)
    stop_apps_and_collect
    if [[ "$MODE" == "dev" ]]; then "${DC[@]}" build; fi
    start_session
    start_monitor
    "${DC[@]}" up -d --no-build "${APP_SERVICES[@]}"
    ;;
  recover)
    "${COLLECT_CMD[@]}" --reason recovery --require-stopped
    ;;
  shell)
    "${DC[@]}" exec "${3:-milo-core}" sh
    ;;
  status)
    "${DC[@]}" ps -a
    ;;
  logs)
    "${DC[@]}" logs -f --timestamps
    ;;
  config)
    "${DC[@]}" config
    ;;
  down)
    stop_apps_and_collect
    "${DC[@]}" down
    ;;
  *)
    echo "Usage: $0 {dev|production} {start|stop|restart|recover|shell|status|logs|config|down} [service]" >&2
    exit 2
    ;;
esac

#!/usr/bin/env bash
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
MODE="${1:-}"
ACTION="${2:-}"

case "$MODE" in
  dev)
    DIR="$HERE/dev"
    COMPOSE="$DIR/compose.dev.yaml"
    BUILD_FLAG="--build"
    ;;
  production)
    DIR="$HERE/production"
    COMPOSE="$DIR/compose.prod.yaml"
    BUILD_FLAG="--no-build"
    ;;
  *) echo "Usage: $0 {dev|production} {start|stop|restart|recover|shell|status|logs|config|down} [service]" >&2; exit 2 ;;
esac

ENV_FILE="$DIR/config.env"
[[ -f "$ENV_FILE" ]] || { echo "Missing $ENV_FILE" >&2; exit 1; }
DC=(docker compose --env-file "$ENV_FILE" -f "$COMPOSE")
PIDFILE="$DIR/.monitor.pid"
READY="$DIR/.monitor.ready"
OUTPUT="$ROOT/logs/$MODE/milo.log"
MONITOR="$HERE/logging/monitor_logs.py"
COLLECT="$HERE/logging/collect_logs.py"
COLLECT_CMD=(python3 "$COLLECT" --compose "$COMPOSE" --env-file "$ENV_FILE" --output "$OUTPUT")

start_monitor() {
  if [[ -f "$PIDFILE" ]] && kill -0 "$(cat "$PIDFILE")" 2>/dev/null; then
    return
  fi
  rm -f "$READY" "$PIDFILE"
  nohup python3 "$MONITOR" \
    --compose "$COMPOSE" --env-file "$ENV_FILE" \
    --output "$OUTPUT" --ready-file "$READY" \
    > "$DIR/.monitor.out" 2>&1 < /dev/null &
  echo "$!" > "$PIDFILE"
  for _ in {1..50}; do
    [[ -f "$READY" ]] && return
    kill -0 "$(cat "$PIDFILE")" 2>/dev/null || break
    sleep 0.1
  done
  echo "Log monitor failed; see $DIR/.monitor.out" >&2
  return 1
}

stop_monitor() {
  if [[ -f "$PIDFILE" ]]; then
    kill "$(cat "$PIDFILE")" 2>/dev/null || true
    rm -f "$PIDFILE" "$READY"
  fi
}

case "$ACTION" in
  start)
    "${COLLECT_CMD[@]}" --reason recovery
    start_monitor

    if ! "${DC[@]}" up -d "$BUILD_FLAG"; then
        stop_monitor
        exit 1
    fi
    ;;
  stop)
    "${DC[@]}" stop
    "${COLLECT_CMD[@]}" --reason shutdown
    stop_monitor
    ;;
  restart)
    "${DC[@]}" stop
    "${COLLECT_CMD[@]}" --reason shutdown
    start_monitor
    "${DC[@]}" up -d "$BUILD_FLAG"
    ;;
  recover) "${COLLECT_CMD[@]}" --reason recovery ;;
  shell) "${DC[@]}" exec "${3:-milo-core}" bash ;;
  status) "${DC[@]}" ps -a ;;
  logs) "${DC[@]}" logs -f --timestamps ;;
  config) "${DC[@]}" config ;;
  down)
    "${DC[@]}" stop
    "${COLLECT_CMD[@]}" --reason shutdown
    stop_monitor
    "${DC[@]}" down
    ;;
  *) echo "Usage: $0 {dev|production} {start|stop|restart|recover|shell|status|logs|config|down} [service]" >&2; exit 2 ;;
esac

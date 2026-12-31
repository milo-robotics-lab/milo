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
APP_SERVICES=()
while IFS= read -r service; do
    [[ "$service" == "milo-monitor" ]] && continue
    APP_SERVICES+=("$service")
done < <("${DC[@]}" config --services)
OUTPUT="$ROOT/logs/$MODE/milo.log"
COLLECT="$HERE/logging/collect_logs.py"
COLLECT_CMD=(python3 "$COLLECT" --compose "$COMPOSE" --env-file "$ENV_FILE" --output "$OUTPUT")

start_monitor() {
    "${DC[@]}" up -d --no-build milo-monitor
}

stop_monitor() {
    "${DC[@]}" stop milo-monitor
}

case "$ACTION" in
  start)
      "${COLLECT_CMD[@]}" --reason recovery

      # Build required images in development.
      if [[ "$MODE" == "dev" ]]; then
          "${DC[@]}" build
      fi

      # Start monitor first.
      start_monitor

      # Start application containers.
      if ! "${DC[@]}" up -d --no-build \
          "${APP_SERVICES[@]}"; then
          stop_monitor
          exit 1
      fi
      ;;

  stop)
      "${DC[@]}" stop "${APP_SERVICES[@]}"

      "${COLLECT_CMD[@]}" --reason shutdown

      stop_monitor
      ;;

  restart)
      "${DC[@]}" stop "${APP_SERVICES[@]}"
      "${COLLECT_CMD[@]}" --reason shutdown

      start_monitor

      "${DC[@]}" up -d --no-build \
          "${APP_SERVICES[@]}"
      ;;

  down)
      "${DC[@]}" stop "${APP_SERVICES[@]}"
      "${COLLECT_CMD[@]}" --reason shutdown

      stop_monitor
      "${DC[@]}" down
      ;;
esac

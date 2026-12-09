#!/usr/bin/env bash
# Start engine API (full power) + UI locally.
set -euo pipefail
cd "$(dirname "$0")"
[ -x ./berkelium-engine ] || { echo "Run ./setup.sh first"; exit 1; }
ENGINE_PATH="$PWD/berkelium-engine" PORT=10000 python3 render/engine/server.py &
ENGINE_PID=$!
trap 'kill $ENGINE_PID' EXIT INT TERM
echo "Berkelium Chess UI: http://localhost:8000/?engine=http://localhost:10000"
echo "Set difficulty slider to Full for maximum strength. Ctrl+C to stop."
python3 -m http.server 8000 --directory render/ui

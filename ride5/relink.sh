#!/bin/bash
# relink.sh [work folder]: after changing the runtime, rebuild only that and link again (the game code is reused)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; WORK="${1:-$ROOT/build/ride5}"
python3 "$ROOT/tools/build64.py" --relink -w "$WORK" -o "$WORK/ride_5_native_recomp" -j "${JOBS:-8}" --opt=-O1

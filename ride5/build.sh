#!/bin/bash
# build.sh [RIDE 5 folder] [work folder]: recompile your own copy of RIDE 5 into a native Apple Silicon program
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
GAME="${1:-$HOME/Games/RIDE 5}"; WORK="${2:-$ROOT/build/ride5}"
EXE="$GAME/ride5/Binaries/Win64/ride5-Win64-Shipping.exe"
"$ROOT/ride5/check.sh" "$GAME"
make -C "$ROOT" build
mkdir -p "$WORK"
PYTHONUNBUFFERED=1 nice -n 10 python3 "$ROOT/tools/recomp_exe.py" "$EXE" --name "RIDE 5 Native" --work-dir "$WORK" --no-dmg -j "${JOBS:-8}" 2>&1 | tee "$WORK/build.log"

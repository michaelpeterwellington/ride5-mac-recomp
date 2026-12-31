#!/bin/bash
# play.sh [work folder]: start the native build. It runs from the copy of the game that build.sh made there;
# saves go in <work folder>/home, not in your Windows saves.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; WORK="${1:-$ROOT/build/ride5}"
[ -x "$WORK/ride_5_native_recomp" ] || { echo "Not built yet: run ride5/build.sh first."; exit 1; }
WORK="$(cd "$WORK" && pwd)"; mkdir -p "$WORK/home"
export ELF64_WIN_ROOT="$WORK/game_stage" ELF64_IMG_DIR="$WORK/prep" HOME="$WORK/home" ELF64_EOS_OFFLINE=1 ELF64_DISABLE_D3D12=1
cd "$WORK/game_stage/ride5/Binaries/Win64"
exec "$WORK/ride_5_native_recomp" -nosplash -d3d11 > "$WORK/last-run.log" 2>&1

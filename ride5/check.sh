#!/bin/bash
# check.sh [RIDE 5 folder]: is this Mac ready to build? Installs and changes nothing.
GAME="${1:-$HOME/Games/RIDE 5}"; bad=0
no(){ echo "MISSING  $1"; bad=1; }; ok(){ echo "ok       $1"; }
[ "$(uname -s)/$(uname -m)" = Darwin/arm64 ] && ok "Apple Silicon Mac" || no "an Apple Silicon Mac (this is $(uname -s)/$(uname -m))"
xcrun --find clang >/dev/null 2>&1 && ok "Xcode command line tools" || no "Xcode command line tools: xcode-select --install"
python3 -c 'import sys; sys.exit(sys.version_info<(3,9))' 2>/dev/null && ok "Python 3.9 or newer" || no "Python 3.9 or newer"
if [ -x /opt/homebrew/bin/brew ]; then
  ok "Homebrew"; need=""
  for p in capstone sdl2 cairo pango molten-vk vulkan-headers lld mono innoextract p7zip; do [ -e "/opt/homebrew/opt/$p" ] || need="$need $p"; done
  [ -z "$need" ] && ok "Homebrew packages" || no "packages: brew install$need"
else no "Homebrew in /opt/homebrew: see https://brew.sh"; fi
[ -f "$GAME/ride5/Binaries/Win64/ride5-Win64-Shipping.exe" ] && ok "RIDE 5 program in $GAME" || no "the Windows version of RIDE 5 in: $GAME"
ls "$GAME"/ride5/Content/Paks/pakchunk0-*.pak >/dev/null 2>&1 && ok "RIDE 5 game data" || no "RIDE 5 game data (ride5/Content/Paks)"
free=$(df -g "$HOME" | awk 'NR==2{print $4}'); [ "$free" -ge 20 ] && ok "disk space (${free} GB free)" || no "disk space: ${free} GB free, 20 GB wanted (much more if the game is on another disk)"
[ $bad = 0 ] && echo "Ready. Next: ride5/build.sh" || echo "Fix the lines marked MISSING, then run this again."
exit $bad

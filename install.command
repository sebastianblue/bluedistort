#!/bin/bash
# Porta Warp installer: builds (if needed) and installs the Audio Unit for Logic Pro.
set -e
cd "$(dirname "$0")"

COMP="Porta Warp.component"
DEST="$HOME/Library/Audio/Plug-Ins/Components"
BUILT="build/PortaWarp_artefacts/Release/AU/$COMP"

echo "== Porta Warp installer (Sebastian Blue) =="

if [ -d "prebuilt/$COMP" ] && [ ! -d "$BUILT" ]; then
  SRC="prebuilt/$COMP"
else
  if ! command -v cmake >/dev/null; then
    echo "cmake not found. Install it with: brew install cmake ninja"; read -n1 -p "Press any key..."; exit 1
  fi
  echo "-> Building (first build takes a few minutes)..."
  GEN=""; command -v ninja >/dev/null && GEN="-G Ninja"
  [ -f build/CMakeCache.txt ] || cmake -S . -B build $GEN -DCMAKE_BUILD_TYPE=Release
  cmake --build build --config Release
  SRC="$BUILT"
fi

echo "-> Installing to $DEST"
mkdir -p "$DEST"
rm -rf "$DEST/$COMP"
cp -R "$SRC" "$DEST/"
xattr -dr com.apple.quarantine "$DEST/$COMP" 2>/dev/null || true
codesign --force --deep -s - "$DEST/$COMP" >/dev/null 2>&1 || true

echo "-> Refreshing the Audio Unit cache"
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true
sleep 2

echo "-> Validating"
if auval -v aufx PWrp Seho 2>&1 | grep -q "AU VALIDATION SUCCEEDED"; then
  echo "OK: Porta Warp installed. Restart Logic, then look under Audio Units > Sebastian Blue > Porta Warp."
else
  echo "Installed, but auval did not pass. Run: auval -v aufx PWrp Seho"
fi
read -n1 -p "Press any key to close..."

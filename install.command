#!/bin/bash
# Sebastian Blue installer: builds (if needed) and installs Porta Warp, Blue Room and Buffering for Logic Pro.
set -e
cd "$(dirname "$0")"

DEST="$HOME/Library/Audio/Plug-Ins/Components"
echo "== Sebastian Blue plugins: Porta Warp + Blue Room + Buffering =="

need_build=0
for C in "Porta Warp" "Blue Room" "Buffering"; do
  [ -d "prebuilt/$C.component" ] || need_build=1
done
if [ $need_build = 1 ] || [ -d build ]; then
  if ! command -v cmake >/dev/null; then
    if [ $need_build = 1 ]; then
      echo "cmake not found. Install it with: brew install cmake ninja"; read -n1 -p "Press any key..."; exit 1
    fi
  else
    echo "-> Building (first build takes a few minutes)..."
    GEN=""; command -v ninja >/dev/null && GEN="-G Ninja"
    [ -f build/CMakeCache.txt ] || cmake -S . -B build $GEN -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
  fi
fi

install_one () {
  local NAME="$1" TARGET="$2"
  local COMP="$NAME.component"
  local SRC="build/${TARGET}_artefacts/Release/AU/$COMP"
  [ -d "$SRC" ] || SRC="prebuilt/$COMP"
  echo "-> Installing $NAME"
  mkdir -p "$DEST"
  rm -rf "${DEST:?}/${COMP:?}"
  cp -R "$SRC" "$DEST/"
  xattr -dr com.apple.quarantine "$DEST/$COMP" 2>/dev/null || true
  codesign --force --deep -s - "$DEST/$COMP" >/dev/null 2>&1 || true
}
install_one "Porta Warp" PortaWarp
install_one "Blue Room" BlueRoom
install_one "Buffering" Buffering

echo "-> Refreshing the Audio Unit cache"
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true
sleep 2

echo "-> Validating"
ok=1
for code in "PWrp" "BRom" "Bufr"; do
  if auval -v aufx $code Seho 2>&1 | grep -q "AU VALIDATION SUCCEEDED"; then echo "   $code: passed"; else echo "   $code: auval did not pass (run: auval -v aufx $code Seho)"; ok=0; fi
done
[ $ok = 1 ] && echo "OK. Restart Logic, then look under Audio Units > Sebastian Blue > Porta Warp / Blue Room / Buffering."
read -n1 -p "Press any key to close..."

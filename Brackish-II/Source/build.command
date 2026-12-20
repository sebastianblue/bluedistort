#!/bin/zsh
set -eu
cd "${0:A:h}"
stage=$(mktemp -d)
au="$stage/Brackish-II.component"
mkdir -p "$au/Contents/MacOS"
cp Info.plist "$au/Contents/"
clang++ -std=c++17 -O3 -fobjc-arc -fvisibility=hidden -arch arm64 -arch x86_64 -mmacosx-version-min=12.0 -bundle Unit.mm Panel.mm -framework Cocoa -framework AudioToolbox -framework AudioUnit -o "$au/Contents/MacOS/Brackish-II"
codesign --force --sign - --timestamp=none "$au"
codesign --verify --strict "$au"
ditto --norsrc --noextattr "$au" ../Brackish-II.component
rm -rf "$stage"

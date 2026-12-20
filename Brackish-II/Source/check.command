#!/bin/zsh
set -eu
cd "${0:A:h}"
bin=$(mktemp -d)
clang++ -O2 -std=c++17 -fobjc-arc Check.mm -framework Cocoa -framework AudioToolbox -o "$bin/test"
"$bin/test" "$@"
rm -rf "$bin"

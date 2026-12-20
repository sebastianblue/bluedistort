#!/bin/zsh
set -eu
cd "${0:A:h}"
folder="$HOME/Library/Audio/Plug-Ins/Components"
target="$folder/Brackish-II.component"
if [[ -e "$target" || -L "$target" ]]; then
  echo "Brackish II already exists in $folder. Nothing has been replaced."
  echo "Move that copy elsewhere first if you want to change versions."
  exit 1
fi
mkdir -p "$folder"
stage=$(mktemp -d "$folder/.Brackish-install.XXXXXXXX")
trap 'rm -rf "$stage"' EXIT
/usr/bin/ditto --norsrc --noextattr Brackish-II.component "$stage/Brackish-II.component"
/usr/bin/codesign --verify --strict --all-architectures "$stage/Brackish-II.component"
mv -n "$stage/Brackish-II.component" "$target"
echo "Installed $target"
echo "Checking the Audio Unit with Apple's auval."
sleep 2
if /usr/bin/auval -v aufx Brk2 SeBu; then
  echo "Passed. Open Logic and choose Audio FX > Audio Units > Sebastian Blue > Brackish II."
else
  echo "Installed, but validation did not pass. If the component wasn't found, restart your Mac and try Logic's Plug-In Manager."
  echo "For an error during validation, keep this output for diagnosis."
  exit 1
fi

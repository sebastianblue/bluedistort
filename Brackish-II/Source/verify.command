#!/bin/zsh
set -eu
cd "${0:A:h}"
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
clang++ -O3 -std=c++17 Verify.cpp -o "$dir/verify"
"$dir/verify" "$dir/codes"
if /usr/bin/python3 -c 'import audioop' 2>/dev/null; then
/usr/bin/python3 - "$dir/codes" <<'PY'
import audioop,sys,struct
f=open(sys.argv[1],'rb')
samples=struct.pack('<65536h', *range(-32768,32768))
for name,enc,dec in [('A',audioop.lin2alaw,audioop.alaw2lin),('mu',audioop.lin2ulaw,audioop.ulaw2lin)]:
 raw=f.read(65536)
 ref=enc(samples,2)
 wrong=sum(a!=b for a,b in zip(raw,ref))
 print(name,'16-bit encode mismatches',wrong,'of 65536')
 assert not wrong
 assert f.read(512)==dec(bytes(range(256)),2)
 print(name,'decode matched all 256 codes')
PY
else
  echo "Skipping independent G.711 comparison. Requires Python 3 with audioop."
fi

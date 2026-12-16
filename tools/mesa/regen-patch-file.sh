#!/bin/bash
# One file's section of tools/mesa/patches26/0001 rebuilt from the local build tree (build/mesa26-linux), for a Mesa
# change made in the tree and tried there first: the section becomes the diff of the tree's file against the release
# (a file the release lacks: against /dev/null), and the whole patch is checked to reproduce the tree's file.
#   tools/mesa/regen-patch-file.sh src/PATH/FILE.c
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
F=$1
B=$ROOT/build/mesa26-linux
P=$ROOT/tools/mesa/patches26/0001-lapis-panfrost-gallium-ios.patch
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
tar xJf "$B/mesa-26.3.1.tar.xz" -C "$T" "mesa-26.3.1/$F" 2>/dev/null || true
ORIG=$T/mesa-26.3.1/$F
[ -f "$ORIG" ] || ORIG=/dev/null
diff -u "$ORIG" "$B/mesa-26.3.1/$F" | sed "1s|.*|--- a/$F|; 2s|.*|+++ b/$F|" > "$T/section.diff" || true
python3 - "$P" "$F" "$T/section.diff" <<'PY'
import sys
p, f, d = sys.argv[1:]
s = open(p).read()
hdr = 'diff -ruN a/%s b/%s\n' % (f, f)
new = hdr + open(d).read()
if hdr in s:
    start = s.index(hdr)
    nxt = s.find('\ndiff -ruN ', start + len(hdr))
    end = nxt + 1 if nxt >= 0 else len(s)
    s = s[:start] + new + s[end:]
else:
    s = s.rstrip('\n') + '\n' + new
open(p, 'w').write(s)
PY
mkdir "$T/check"
tar xJf "$B/mesa-26.3.1.tar.xz" -C "$T/check"
for p in "$ROOT"/tools/mesa/patches26/*.patch; do patch -s -d "$T/check/mesa-26.3.1" -p1 < "$p"; done
cmp "$T/check/mesa-26.3.1/$F" "$B/mesa-26.3.1/$F" && echo "regen-patch-file: $F: the patch reproduces the tree"

#!/bin/bash
# A Mesa build's out/ (local build-mesa26-linux.sh or CI's lapis-mesa26
# artifact) made fit for the iOS 27 small image: the library at
# /hakios/lib/liblapis_gallium.dylib, the test pointed at it, both headers
# marked arm64e (cpusubtype 0x80000002) as hakios does for its own userland,
# signed ad hoc. With a tree given, installs into its lib/ and bin/.
#
#   tools/mesa/lapis27_mesa_adapt.sh OUTDIR DEST [TREE]
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
SRC=$1 DEST=$2 TREE=${3:-}
INT=${THEOS:-$HOME/theos}/toolchain/linux/iphone/bin/install_name_tool
LDID=$ROOT/reference/ldid/ldid
mkdir -p "$DEST"
cp "$SRC/liblapis_gallium.dylib" "$SRC/lapis_galliumtest" "$DEST/"
"$INT" -id /hakios/lib/liblapis_gallium.dylib "$DEST/liblapis_gallium.dylib"
for old in /usr/standalone/update/ICE17.Release.bbfw @rpath/liblapis_gallium.dylib; do
	"$INT" -change "$old" /hakios/lib/liblapis_gallium.dylib "$DEST/lapis_galliumtest"
done
for f in "$DEST/liblapis_gallium.dylib" "$DEST/lapis_galliumtest"; do
	printf '\x02\x00\x00\x80' | dd of="$f" bs=1 seek=8 conv=notrunc status=none
	"$LDID" -Cadhoc -S "$f"
done
if [ -n "$TREE" ]; then
	install -m755 "$DEST/liblapis_gallium.dylib" "$TREE/lib/liblapis_gallium.dylib"
	install -m755 "$DEST/lapis_galliumtest" "$TREE/bin/lapis_galliumtest"
fi
ls -la "$DEST"

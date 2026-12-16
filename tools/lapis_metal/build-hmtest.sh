#!/bin/bash
# lapis_hmtest for iOS 27 (G3 step 1): lapis_hakios_metal.c (hakios_metal.h over liblapis_gallium) and the test,
# one executable linked against the phone's /hakios/lib/liblapis_gallium.dylib. Built on this Linux machine with
# LLVM 20 (~/.local/opt/mesa-host), the iPhoneOS 16.5 SDK and theos' ld64 (chained fixups, as iOS 27's dyld wants
# them in an arm64e-marked image), the header marked arm64e and signed ad hoc as hakios's userland is.
#
#   tools/lapis_metal/build-hmtest.sh GALLIUM_DYLIB OUT
#     GALLIUM_DYLIB  an iOS 27-adapted liblapis_gallium.dylib (tools/mesa/lapis27_mesa_adapt.sh) to link against
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
GALLIUM=$1 OUT=$2
H=${MESA_HOST:-$HOME/.local/opt/mesa-host}
LLVM=$H/usr/lib/llvm-20/bin
TB=${THEOS:-$HOME/theos}/toolchain/linux/iphone/bin
SDK=$ROOT/reference/sdks/iPhoneOS16.5.sdk
HAKIOS_METAL_INC=$ROOT/reference/hakios-xnu-kernel/components/metal/plugin/include
export LD_LIBRARY_PATH=$H/usr/lib/x86_64-linux-gnu:$H/usr/lib/llvm-20/lib
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

for k in fill_id tri_flat_vs tri_flat_fs; do
	"$LLVM/llvm-as" "$ROOT/tools/lapis_metal/kernels/$k.ll" -o "$W/$k.bc"
	(cd "$W" && xxd -i $k.bc | sed 's/unsigned char/static const unsigned char/; s/unsigned int/static const unsigned int/') > "$W/${k}_bc.h"
done
"$LLVM/clang" -target arm64-apple-ios16.0 -isysroot "$SDK" -fuse-ld="$TB/ld" -Wl,-fixup_chains -O2 -Wall -Wextra \
	-Wno-unused-parameter -I"$HAKIOS_METAL_INC" -I"$W" -o "$OUT" \
	"$ROOT/tools/lapis_metal/lapis_hakios_metal.c" "$ROOT/tools/lapis_metal/lapis_hmtest.c" "$GALLIUM" \
	-framework IOSurface -framework CoreFoundation
"$TB/otool" -l "$OUT" | grep -q LC_DYLD_CHAINED_FIXUPS || { echo "build-hmtest.sh: no chained fixups"; exit 1; }
printf '\x02\x00\x00\x80' | dd of="$OUT" bs=1 seek=8 conv=notrunc status=none
"$ROOT/reference/ldid/ldid" -Cadhoc -S "$OUT"
"$TB/otool" -L "$OUT" | sed -n 2,3p
ls -la "$OUT"

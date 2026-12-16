#!/bin/bash
# hakios's Metal plug-in for CoreAnimation (components/metal/plugin/plugin/HakiosMetalCA.m + ca_paths.c) built over the
# Mali core -- tools/lapis_metal/lapis_hakios_metal.c (hakios_metal.h over liblapis_gallium) in place of hakios's
# Adreno libhakios-metal.a and Mesa archives -- as hakios's darwin/userland/metal.sh builds it: xnu-clang, arm64e,
# theos' ld64, pacstrip, ldid. And lapis_mtltest, which drives it through Metal.framework.
#
#   tools/lapis_metal/build-hakiosmetal.sh GALLIUM_DYLIB OUTDIR
#     GALLIUM_DYLIB  an iOS 27-adapted liblapis_gallium.dylib (tools/mesa/lapis27_mesa_adapt.sh)
#     OUTDIR         gets HakiosMetal.bundle/{HakiosMetal,Info.plist} and lapis_mtltest
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
GALLIUM=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
OUT=$(mkdir -p "$2" && cd "$2" && pwd)
HK=$ROOT/reference/hakios-xnu-kernel
H=${MESA_HOST:-$HOME/.local/opt/mesa-host}
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

# the kernels the test's .metallib carries, as bitcode headers
for k in fill_id tri_flat_vs tri_flat_fs; do
	LD_LIBRARY_PATH=$H/usr/lib/x86_64-linux-gnu:$H/usr/lib/llvm-20/lib "$H/usr/lib/llvm-20/bin/llvm-as" \
		"$ROOT/tools/lapis_metal/kernels/$k.ll" -o "$W/$k.bc"
	(cd "$W" && xxd -i $k.bc | sed 's/unsigned char/static const unsigned char/; s/unsigned int/static const unsigned int/') > "$W/${k}_bc.h"
done

export IOS=${IOS:-$HOME/ios27} OBJ=$W XNU_CLANG_DIR=${XNU_CLANG_DIR:-/usr/lib/llvm-21/bin}
export DARWIN_SDK=$ROOT/reference/sdks/iPhoneOS16.5.sdk TOOLCHAIN=llvm LDID=$ROOT/reference/ldid/ldid BOARD=
export HAKIOS_DEVICES=$ROOT/device/xnu27 PATH=$ROOT/reference/xnu-12377-hakios-deps/host/bin:$PATH
cd "$HK"
GALLIUM=$GALLIUM ROOT=$ROOT W=$W OUT=$OUT bash -c '
set -e
source darwin/userland/env.sh 2>/dev/null
M=$IOS_REPO/components/metal/plugin
M2V_LEFT=
for f in open first_problem status formats variant_hook; do
	M2V_LEFT="$M2V_LEFT -Wl,-U,_native_bridge_metal_$f"
done
$DYN -bundle -framework Foundation -framework IOKit -framework IOSurface -framework Metal -lobjc \
	-I"$M/include" -I"$M/plugin" -o "$W/HakiosMetal" "$M/plugin/HakiosMetalCA.m" "$M/plugin/ca_paths.c" \
	"$ROOT/tools/lapis_metal/lapis_hakios_metal.c" "$ROOT/tools/lapis_metal/lapis_metal_quirks.m" "$GALLIUM" $M2V_LEFT
pac_strip "$W/HakiosMetal"
"$LDID" -S "$W/HakiosMetal"
mkdir -p "$OUT/HakiosMetal.bundle"
cp "$W/HakiosMetal" "$OUT/HakiosMetal.bundle/HakiosMetal"
cp "$M/plugin/HakiosMetal.plist" "$OUT/HakiosMetal.bundle/Info.plist"
$DYN -framework Foundation -framework Metal -framework IOKit -lobjc -I"$W" -o "$W/lapis_mtltest" \
	"$ROOT/tools/lapis_metal/lapis_mtltest.m"
pac_strip "$W/lapis_mtltest"
"$LDID" -S "$W/lapis_mtltest"
cp "$W/lapis_mtltest" "$OUT/lapis_mtltest"
'
ls -la "$OUT" "$OUT/HakiosMetal.bundle"

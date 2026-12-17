#!/usr/bin/env bash
set -euo pipefail
umask 077
d=device/experiments/ui-k435-lod-controls
o=$(mkdir -p "${1:?output directory required}" && cd "$1" && pwd)
export PYTHONDONTWRITEBYTECODE=1
test ! -e "$o/lapis_content_test.m"
python3 "$d/make-air.py" "$o"
center=${2:-}
case "$center" in ""|--center-controls|--isolated-controls) ;; *) exit 2 ;; esac
b=$(cat artifacts/.gpu-k433-mip-build-latest)
python3 "$d/stage.py" "$b" "$o"
if [[ -n "$center" ]]; then python3 "$d/add-centered.py" "$o"; fi
if [[ "$center" = --isolated-controls ]]; then python3 device/experiments/ui-k437-isolated-lods/isolate.py "$o"; fi
a=$(cat artifacts/.gpu-k432-mip-build-latest)
cp "$a"/{lapis_test_air.h,r32-oracle.h,rt0_write.ll,rt2_write.ll,rt2_fetch.ll} "$o/"
cp device/experiments/ui-k433-mip-control/mip_read*.ll "$o/"
sed -e 's/rt2_fetch mip_read1/rt2_fetch mip_read0 mip_read1 lod_fetch0 lod_fetch1 lod_filtered_const lod_filtered_nearest lod_filtered_linear/' -e 's/rt\[02\]_\*|mip_read\*/rt[02]_*|mip_read*|lod_*/' "$a/build-staged.sh" > "$o/build-staged.sh"
if [[ -n "$center" ]]; then
    sed -i -e 's/lod_filtered_linear/lod_filtered_linear lod_center_const lod_center_nearest lod_center_linear/' "$o/build-staged.sh"
fi
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
export HAKIOS_CA_SOURCE="$PWD/artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"
export LAPIS_CORE_SOURCE="$b/lapis_hakios_metal.c" LAPIS_CONTENT_TEST_SOURCE="$o/lapis_content_test.m" LAPIS_RT2_SOURCE="$o"
bash "$o/build-staged.sh" "$a/gallium/liblapis_gallium.dylib" "$o/out" > "$o/build.log" 2>&1 || { tail -50 "$o/build.log"; exit 1; }
cmp "$o/out/HakiosMetal.bundle/HakiosMetal" "$b/root/lib/HakiosMetal.bundle/HakiosMetal"

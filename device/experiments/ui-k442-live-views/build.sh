#!/usr/bin/env bash
set -euo pipefail
umask 077
out=$(realpath "${1:?pass a fresh output directory}")
d=device/experiments/ui-k442-live-views
base="$PWD/artifacts/.gpu-k441-txf.jJJhyL"
fixtures="$PWD/artifacts/.gpu-k440-fetch.LmyPhf"
if [ ! -f "$out/liblapis_gallium.dylib" ]; then
    python3 -B "$d/trace-stage.py" "$out"
    python3 -B "$d/build-gallium.py" "$out"
fi
test ! -e "$out/root.apfs"
python3 -B "$d/stage.py" "$out"
python3 -B "$d/stage-air.py" "$out"
cp "$fixtures"/{lapis_test_air,r32-oracle}.h "$out/"
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
export HAKIOS_CA_SOURCE="$PWD/artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"
export LAPIS_CORE_SOURCE="$PWD/artifacts/.gpu-k433-source.SK6SiH/lapis_hakios_metal.c"
export LAPIS_CONTENT_TEST_SOURCE="$out/lapis_content_test.m" LAPIS_RT2_SOURCE="$out"
bash "$out/build-staged.sh" "$out/liblapis_gallium.dylib" "$out/out" > "$out/build.log" 2>&1 || {
    tail -50 "$out/build.log"
    exit 1
}
cmp "$out/out/HakiosMetal.bundle/HakiosMetal" "$base/root/lib/HakiosMetal.bundle/HakiosMetal"
python3 -B device/experiments/ui-k435-lod-controls/package.py "$out" --live-base "$base"
(cd "$out" && sha256sum -c SHA256SUMS)

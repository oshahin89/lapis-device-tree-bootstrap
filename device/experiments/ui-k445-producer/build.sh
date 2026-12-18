#!/usr/bin/env bash
set -euo pipefail
umask 077
out=$(realpath "${1:?pass fresh output directory}")
shift
d=device/experiments/ui-k445-producer
base="$PWD/artifacts/.gpu-k444-spatial.6XiBiq"
if [ ! -f "$out/liblapis_gallium.dylib" ]; then
    python3 -B "$d/stage-native.py" "$out"
    python3 -B "$d/build-gallium.py" "$out"
fi
python3 -B "$d/stage-core.py" "$out" "$@"
cp "$base"/{lapis_test_air,r32-oracle,k444_spatial}.h "$out/"
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
export HAKIOS_CA_SOURCE="$PWD/artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"
export LAPIS_CORE_SOURCE="$out/lapis_hakios_metal.c"
export LAPIS_CONTENT_TEST_SOURCE="$out/lapis_content_test.m" LAPIS_RT2_SOURCE="$base"
bash "$base/build-staged.sh" "$out/liblapis_gallium.dylib" "$out/out" > "$out/build.log" 2>&1 || {
    tail -50 "$out/build.log"
    exit 1
}
args=()
if [ "${1:-}" = --readback ]; then args+=(--producer-readback); fi
python3 -B device/experiments/ui-k435-lod-controls/package.py "$out" --producer-base "$base" "${args[@]}"
(cd "$out" && sha256sum -c SHA256SUMS)

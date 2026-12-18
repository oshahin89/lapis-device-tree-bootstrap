#!/usr/bin/env bash
set -euo pipefail
umask 077
out=$(realpath "${1:?pass fresh output directory}")
capture=$(realpath "${2:?pass private K446 capture}")
shift 2
d=device/experiments/ui-k448-nonfinite
base="$PWD/artifacts/.gpu-k444-spatial.6XiBiq"
python3 -B "$d/prepare.py" "$out" "$capture"
python3 -B "$d/stage-fixture.py" "$out" "$@"
python3 -B "$d/stage-core.py" "$out" "$@"
if [ ! -f "$out/liblapis_gallium.dylib" ]; then
    python3 -B "$d/build-gallium.py" "$out"
fi
cp "$base"/{lapis_test_air,r32-oracle,k444_spatial}.h "$out/"
sed 's/-o "$W\/lapis_content_test" "$LAPIS_CONTENT_TEST_SOURCE"/-o "$W\/lapis_content_test" "$LAPIS_CONTENT_TEST_SOURCE" -lz/' "$base/build-staged.sh" > "$out/build-staged.sh"
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
export HAKIOS_CA_SOURCE="$out/HakiosMetalCA.m"
export LAPIS_CORE_SOURCE="$out/lapis_hakios_metal.c" LAPIS_CONTENT_TEST_SOURCE="$out/lapis_content_test.m" LAPIS_RT2_SOURCE="$base"
bash "$out/build-staged.sh" "$out/liblapis_gallium.dylib" "$out/out" > "$out/build.log" 2>&1 || { tail -50 "$out/build.log"; exit 1; }
args=()
if [ "${1:-}" = --active ]; then args+=(--early-readback); fi
python3 -B device/experiments/ui-k435-lod-controls/package.py "$out" --nonfinite-base artifacts/.gpu-k447-replay.HJIGoR "${args[@]}"
(cd "$out" && sha256sum -c SHA256SUMS)

#!/usr/bin/env bash
set -euo pipefail
umask 077
out=$(realpath "${1:?pass a fresh output directory}")
shift
d=device/experiments/ui-k444-spatial
base="$PWD/artifacts/.gpu-k443-native-views.5xxIxE"
python3 -B "$d/spatial-oracle.py" "$out/k444_spatial.h"
python3 -B "$d/stage.py" "$out"
cp "$base"/{lapis_test_air,r32-oracle}.h "$out/"
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
export HAKIOS_CA_SOURCE="$PWD/artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"
export LAPIS_CORE_SOURCE="$base/lapis_hakios_metal.c"
export LAPIS_CONTENT_TEST_SOURCE="$out/lapis_content_test.m" LAPIS_RT2_SOURCE="$out"
if [ "${1:-}" = --readback ]; then
    python3 -B "$d/stage-readback.py" "$out"
    export LAPIS_CORE_SOURCE="$out/lapis_hakios_metal.c"
    # Distinguishable marker, unchanged control sequence.
    sed -i 's/K444 spatial oracle and isolated chain cases/K444 intrusive live readback and spatial controls/' "$out/lapis_content_test.m"
fi
bash "$out/build-staged.sh" "$base/liblapis_gallium.dylib" "$out/out" > "$out/build.log" 2>&1 || {
    tail -50 "$out/build.log"
    exit 1
}
if [ "${1:-}" != --readback ]; then
    cmp "$out/out/HakiosMetal.bundle/HakiosMetal" "$base/root/lib/HakiosMetal.bundle/HakiosMetal"
fi
python3 -B device/experiments/ui-k435-lod-controls/package.py "$out" --spatial-base "$base" "$@"
(cd "$out" && sha256sum -c SHA256SUMS)

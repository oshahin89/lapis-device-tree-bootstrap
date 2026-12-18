#!/usr/bin/env bash
set -euo pipefail
umask 077
out=$(realpath "${1:?pass fresh output directory}")
capture=$(realpath "${2:?pass private K446 capture}")
d=device/experiments/ui-k447-runtime-replay
base="$PWD/artifacts/.gpu-k444-spatial.6XiBiq"
python3 -B "$d/prepare-replay.py" "$capture" "$out"
python3 -B "$d/stage.py" "$out"
python3 -B "$d/build-gallium.py" "$out"
cp "$base"/{lapis_test_air,r32-oracle,k444_spatial}.h "$out/"
cp "$d/replay.m" "$out/lapis_content_test.m"
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
export HAKIOS_CA_SOURCE="$PWD/artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"
export LAPIS_CORE_SOURCE="$out/lapis_hakios_metal.c" LAPIS_CONTENT_TEST_SOURCE="$out/lapis_content_test.m" LAPIS_RT2_SOURCE="$base"
bash "$base/build-staged.sh" "$out/liblapis_gallium.dylib" "$out/out" > "$out/build.log" 2>&1 || { tail -50 "$out/build.log"; exit 1; }
python3 -B device/experiments/ui-k435-lod-controls/package.py "$out" --runtime-replay-base artifacts/.gpu-k446-xr-producer.gRvPb3
(cd "$out" && sha256sum -c SHA256SUMS)

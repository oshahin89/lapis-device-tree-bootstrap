#!/usr/bin/env bash
set -euo pipefail
umask 077
out=$(realpath "${1:?pass fresh output directory}")
d=device/experiments/ui-k446-xr-producer
base="$PWD/artifacts/.gpu-k444-spatial.6XiBiq"
python3 -B "$d/stage.py" "$out"
python3 -B "$d/build-gallium.py" "$out"
cp "$base"/{lapis_test_air,r32-oracle,k444_spatial}.h "$out/"
cp "$base"/*.ll "$out/"
cp "$d/xr-sample.ll" "$out/k446_xr_sample.ll"
cp "$d/buffer-vertex.ll" "$out/k446_buffer_vs.ll"
cp "$d/constant-fragment.ll" "$out/k446_const_fs.ll"
sed -e 's/k444_edge_linear; do/k444_edge_linear k446_xr_sample k446_buffer_vs k446_const_fs; do/' \
    -e 's/k444_edge_\*) src=/k444_edge_*|k446_*) src=/' "$base/build-staged.sh" > "$out/build-staged.sh"
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
export HAKIOS_CA_SOURCE="$PWD/artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"
export LAPIS_CORE_SOURCE="$out/lapis_hakios_metal.c" LAPIS_CONTENT_TEST_SOURCE="$out/lapis_content_test.m" LAPIS_RT2_SOURCE="$out"
bash "$out/build-staged.sh" "$out/liblapis_gallium.dylib" "$out/out" > "$out/build.log" 2>&1 || { tail -50 "$out/build.log"; exit 1; }
python3 -B device/experiments/ui-k435-lod-controls/package.py "$out" --xr-producer-base artifacts/.gpu-k445-producer.XnPhSq
(cd "$out" && sha256sum -c SHA256SUMS)

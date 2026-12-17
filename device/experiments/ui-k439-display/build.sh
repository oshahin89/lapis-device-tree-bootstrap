#!/usr/bin/env bash
set -euo pipefail
umask 077
out=$(realpath "${1:?pass a fresh mktemp output directory}")
test -d "$out"
test ! -e "$out/lapis_content_test.m"
base=artifacts/.gpu-k438-sampler-matrix.jRejVi
d=device/experiments/ui-k439-display
python3 -B "$d/stage.py" "$out"
cp "$base"/{lapis_test_air,r32-oracle}.h "$out/"
python3 -B "$d/build-kernel.py" "$out" > "$out/kernel-build.log" 2>&1 &
kernel_pid=$!
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
export HAKIOS_CA_SOURCE="$PWD/artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"
export LAPIS_CORE_SOURCE="$PWD/artifacts/.gpu-k433-source.SK6SiH/lapis_hakios_metal.c"
export LAPIS_CONTENT_TEST_SOURCE="$out/lapis_content_test.m" LAPIS_RT2_SOURCE="$PWD/$base"
if ! bash "$base/build-staged.sh" artifacts/.gpu-k432-mip-build.tlFLmZ/gallium/liblapis_gallium.dylib "$out/out" > "$out/build.log" 2>&1; then
    tail -50 "$out/build.log"
    wait "$kernel_pid" || tail -50 "$out/kernel-build.log"
    exit 1
fi
cmp "$out/out/HakiosMetal.bundle/HakiosMetal" "$base/root/lib/HakiosMetal.bundle/HakiosMetal"
wait "$kernel_pid" || { tail -60 "$out/kernel-build.log"; exit 1; }
python3 -B device/experiments/ui-k435-lod-controls/package.py "$out" --retention-base "$base"
(cd "$out" && sha256sum -c SHA256SUMS)

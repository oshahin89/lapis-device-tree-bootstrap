#!/usr/bin/env bash
set -euo pipefail
umask 077

base=artifacts/.gpu-k437-isolated-lods.T9OWbD
out=$(realpath "${1:?pass a fresh mktemp output directory}")
test -d "$out"
test ! -e "$out/lapis_content_test.m"
test ! -e "$out/out"
d=device/experiments/ui-k438-gpu-controls

printf '%s  %s\n' 93935c70c5a5531a8990a01d273bbcd6b64cac1c00c9f51342780d87f65eb3fb "$base/k437-isolated-lodsa.img" | sha256sum -c -
python3 -B "$d/stage.py" "$base" "$out"
cp "$base"/{lapis_test_air,r32-oracle}.h "$out/"
cp "$base"/*.ll "$out/"
sed 's/lod_fetch0 lod_fetch1 /lod_fetch0 lod_fetch1 lod_matrix_fetch1 /' "$base/build-staged.sh" > "$out/build-staged.sh"
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
export HAKIOS_CA_SOURCE="$PWD/artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"
export LAPIS_CORE_SOURCE="$PWD/artifacts/.gpu-k433-source.SK6SiH/lapis_hakios_metal.c"
export LAPIS_CONTENT_TEST_SOURCE="$out/lapis_content_test.m"
export LAPIS_RT2_SOURCE="$out"
gallium=artifacts/.gpu-k432-mip-build.tlFLmZ/gallium/liblapis_gallium.dylib
bash "$out/build-staged.sh" "$gallium" "$out/out" > "$out/build.log" 2>&1 || { tail -50 "$out/build.log"; exit 1; }
cmp "$out/out/HakiosMetal.bundle/HakiosMetal" "$base/root/lib/HakiosMetal.bundle/HakiosMetal"
python3 -B "$d/test-offline.py" "$base" "$out"
python3 -B device/experiments/ui-k435-lod-controls/test-native.py "$out"
python3 -B device/experiments/ui-k435-lod-controls/package.py "$out" --matrix-base "$base"
(cd "$out" && sha256sum -c SHA256SUMS)

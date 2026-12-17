#!/usr/bin/env bash
# Run from the repository root using the local K428 staged inputs.
set -euo pipefail
test "$#" -eq 1
dest=$(mkdir -p "$1" && cd "$1" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
previous="$PWD/artifacts/.gpu-k428-rt2-controls"

# Stage the exact source behind the K428 result in a fresh build directory.
test ! -e "$dest/lapis_content_test.m"
(cd "$previous" && sha256sum -c <<'SUM'
7938138719cfd33ff701c01630075138e14e6114288420a404e6ac5c2fb088a7  lapis_content_test.m
SUM
)
cp "$previous"/{lapis_content_test.m,lapis_test_air.h} "$dest/"
patch --fuzz=0 -d "$dest" -p1 < "$here/calibrated-r32.patch"
cp "$here"/{r32-oracle.h,rt0_write.ll} "$dest/"
cp "$here"/../ui-k428-rt2-controls/rt2_{write,fetch}.ll "$dest/"
sed -e 's/content_copy_fs rt2_write/content_copy_fs rt0_write rt2_write/' \
    -e 's/case "\$k" in rt2_\*)/case "$k" in rt[02]_*)/' \
    "$previous/build.sh" > "$dest/build-staged.sh"

export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1
export THEOS="${THEOS:-$HOME/theos}" XNU_CLANG_DIR="${XNU_CLANG_DIR:-/usr/lib/llvm-21/bin}"
export HAKIOS_CA_SOURCE="$PWD/artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"
export LAPIS_CORE_SOURCE="$PWD/artifacts/.gpu-k427-live-texture/lapis_hakios_metal.c"
export LAPIS_RT2_SOURCE="$dest" LAPIS_CONTENT_TEST_SOURCE="$dest/lapis_content_test.m"
bash "$dest/build-staged.sh" "$PWD/artifacts/.gpu-shader-cache-k422/root/lib/liblapis_gallium.dylib" "$dest/out"
cmp "$previous/root/lib/HakiosMetal.bundle/HakiosMetal" "$dest/out/HakiosMetal.bundle/HakiosMetal"
cmp "$previous/root/lib/liblapis_gallium.dylib" "$PWD/artifacts/.gpu-shader-cache-k422/root/lib/liblapis_gallium.dylib"

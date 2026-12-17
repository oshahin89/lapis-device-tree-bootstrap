#!/usr/bin/env bash
set -euo pipefail
test "$#" -eq 1
dest=$(mkdir -p "$1" && cd "$1" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
k429="$PWD/artifacts/.gpu-k429-r32float-build.7BJzH0"
k431=$(cat artifacts/.gpu-k431-charge-build-latest)
test ! -e "$dest/lapis_content_test.m"
(cd "$k429" && sha256sum -c <<'SUM'
bde157590427c2d8ee768e168cbddd883323993f209e1999f99a4fc0c24f3f57  lapis_content_test.m
SUM
)
(cd "$k431" && sha256sum -c <<'SUM'
3a0b60f496c9d4d397b9a85173a63207e13f90eb10f2f76547586b23d07b9b0d  lapis_hakios_metal.c
SUM
)
cp "$k431/lapis_hakios_metal.c" "$dest/"
cp "$k429"/{lapis_content_test.m,lapis_test_air.h,r32-oracle.h,rt0_write.ll,rt2_write.ll,rt2_fetch.ll} "$dest/"
cp "$here"/mip_read*.ll "$dest/"
patch --fuzz=0 -d "$dest" -p1 < "$here/mip-regression.patch"
patch --fuzz=0 -d "$dest" -p1 < "$here/adapter.patch"
sed -e 's/rt2_write rt2_fetch;/rt2_write rt2_fetch mip_read1 mip_read2;/' \
    -e 's/in rt\[02\]_\*)/in rt[02]_*|mip_read*)/' \
    "$k429/build-staged.sh" > "$dest/build-staged.sh"
python3 "$here/build-gallium.py" "$dest/gallium"
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1
export THEOS="${THEOS:-$HOME/theos}" XNU_CLANG_DIR="${XNU_CLANG_DIR:-/usr/lib/llvm-21/bin}"
export HAKIOS_CA_SOURCE="$PWD/artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"
export LAPIS_CORE_SOURCE="$dest/lapis_hakios_metal.c"
export LAPIS_RT2_SOURCE="$dest" LAPIS_CONTENT_TEST_SOURCE="$dest/lapis_content_test.m"
bash "$dest/build-staged.sh" "$dest/gallium/liblapis_gallium.dylib" "$dest/out"

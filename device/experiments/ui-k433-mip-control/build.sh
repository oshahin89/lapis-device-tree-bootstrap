#!/usr/bin/env bash
set -euo pipefail
test "$#" -eq 1
out=$(mkdir -p "$1" && cd "$1" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
baseline=$(cat artifacts/.gpu-k432-mip-build-latest)
test ! -e "$out/lapis_content_test.m"
(cd "$baseline" && sha256sum -c <<'SUM'
b8c0e7f7dd4e220ca252f875a1be6aaa7dd0e063b08f9b6e6970c6a89c6bb5f0  lapis_hakios_metal.c
5b46dd47411e1405a7f43f707fb5b3b3aba1ac8e831f2864f736a9f52e789904  lapis_content_test.m
ce93c04a8972da45ffe27c9d0103c5dc2f86dd5d31e174569b2b468e805b490a  gallium/liblapis_gallium.dylib
SUM
)
cp "$baseline"/{lapis_hakios_metal.c,lapis_content_test.m,lapis_test_air.h,r32-oracle.h,rt0_write.ll,rt2_write.ll,rt2_fetch.ll} "$out/"
cp "$here"/mip_read*.ll "$out/"
for source in lapis_content_test.m lapis_hakios_metal.c; do
    patch --fuzz=0 -d "$out" -p1 < "$here/$source.patch"
done
sed 's/rt2_fetch mip_read1/rt2_fetch mip_read0 mip_read1/' "$baseline/build-staged.sh" > "$out/build-staged.sh"
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1
export THEOS="${THEOS:-$HOME/theos}" XNU_CLANG_DIR="${XNU_CLANG_DIR:-/usr/lib/llvm-21/bin}"
export HAKIOS_CA_SOURCE="$PWD/artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"
export LAPIS_CORE_SOURCE="$out/lapis_hakios_metal.c"
export LAPIS_RT2_SOURCE="$out" LAPIS_CONTENT_TEST_SOURCE="$out/lapis_content_test.m"
bash "$out/build-staged.sh" "$baseline/gallium/liblapis_gallium.dylib" "$out/out"

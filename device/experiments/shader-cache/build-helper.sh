#!/usr/bin/env bash
set -euo pipefail
umask 077
root=$(pwd)
out=$(realpath "${1:?new output file}")
test ! -e "$out"
abi=$(sha256sum "${2:?signed Gallium binary}" | cut -d' ' -f1)
[[ "$abi" =~ ^[a-f0-9]{64}$ ]]
build=${3:-K450}
[[ "$build" =~ ^[A-Za-z0-9-]{1,32}$ ]]
/usr/lib/llvm-21/bin/clang -target arm64-apple-ios16.5 \
  -isysroot "$root/reference/sdks/iPhoneOS16.5.sdk" \
  --ld-path="$root/reference/xnu-12377-hakios-deps/host/bin/ld64" \
  -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations "-DCACHE_ABI=\"lapis-$abi\"" "-DCACHE_BUILD=\"$build\"" \
  "$root/device/experiments/shader-cache/cache-init.c" -o "$out"
"$root/reference/ldid/ldid" -S "$out"
sha256sum "$out"

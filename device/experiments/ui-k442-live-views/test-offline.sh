#!/usr/bin/env bash
set -euo pipefail
out=${1:?pass the completed K442 output directory}
host=${MESA_HOST:-$HOME/.local/opt/mesa-host}
export LD_LIBRARY_PATH="$host/usr/lib/x86_64-linux-gnu:$host/usr/lib/llvm-20/lib"
for variant in near linear; do
    shader="$out/k442_blur_$variant"
    "$host/usr/lib/llvm-20/bin/llvm-as" "$shader.ll" -o "$shader.bc"
    build/mesa26-linux/native/src/compiler/air/air2nir --interface "$shader.bc" > "$shader.interface"
    grep -q 'kind=3[[:space:]]\+index=3' "$shader.interface"
    grep -q 'kind=0[[:space:]]\+index=1' "$shader.interface"
    grep -q 'kind=5[[:space:]]\+index=1.*__air_sampler_state' "$shader.interface"
    artifacts/.gpu-k441-txf.jJJhyL/test-native-fixed 11 "$shader.bc" > "$shader.asm"
    test "$(grep -c 'TEX_SINGLE\|TEXC' "$shader.asm")" -eq 13
    test "$(grep -c 'txl .*0x20031801' "$shader.asm")" -eq 13
    printf 'PASS %s thirteen filtered FP16 taps, texture 3/sampler 1\n' "$variant"
done
python3 - <<'PY'
import struct
half = lambda x: struct.unpack("<e", struct.pack("<e", x))[0]
for value in (0.125, 0.25, 0.375, 0.5):
    total = half(value * 4)
    for _ in range(12):
        total = half(total + value)
    assert half(total / 16) == value
assert struct.pack("<e", 0.375) == bytes.fromhex("0036")
print("PASS independent half-float 13-tap and fractional oracle")
PY

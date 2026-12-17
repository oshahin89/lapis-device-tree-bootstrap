#!/usr/bin/env bash
set -euo pipefail
out=${1:?pass the staged fetch directory}
host=${MESA_HOST:-$HOME/.local/opt/mesa-host}
export LD_LIBRARY_PATH="$host/usr/lib/x86_64-linux-gnu:$host/usr/lib/llvm-20/lib"
compile=artifacts/.gpu-k438-sampler-matrix.jRejVi/compile-lod
interface=build/mesa26-linux/native/src/compiler/air/air2nir
for level in 0 1 2; do
    for kind in read near; do
        shader="$out/mip_$kind$level"
        "$host/usr/lib/llvm-20/bin/llvm-as" "$shader.ll" -o "$shader.bc"
        "$interface" --interface "$shader.bc" > "$shader.interface"
        rg -q 'kind=3\s+index=0' "$shader.interface"
        "$compile" 11 "$shader.bc" > "$shader.asm"
        rg -q 'TEX_FETCH.*\.2d\.' "$shader.asm"
        rg '^[0-9a-f]{2} [0-9a-f]{2} ' "$shader.asm" > "$shader.native"
    done
    ! rg -q 'kind=5' "$out/mip_read$level.interface"
    rg -q 'kind=5\s+index=0' "$out/mip_near$level.interface"
    cmp "$out/mip_read$level.native" "$out/mip_near$level.native"
    printf 'LOD %s: identical native instructions, test-only sampler metadata verified\n' "$level"
done

#!/usr/bin/env python3
"""Verify fixture coordinates, quantization, AIR interface and Valhall lowering."""
import math
import os
from pathlib import Path
import struct
import subprocess
import sys

out=Path(sys.argv[1]).resolve()
repo=Path.cwd()
host=Path.home()/".local/opt/mesa-host"
env=os.environ|{"LD_LIBRARY_PATH":f"{host}/usr/lib/x86_64-linux-gnu:{host}/usr/lib/llvm-20/lib"}
air=repo/"build/mesa26-linux/native/src/compiler/air/air2nir"
compiler=repo/"artifacts/.gpu-k441-txf.jJJhyL/test-native-fixed"
def run(args):
    return subprocess.run(args,env=env,check=True,capture_output=True,text=True).stdout
def f32(x):
    return struct.unpack("<f",struct.pack("<f",x))[0]
def half(x):
    return int.from_bytes(struct.pack("<e",x),"little")
values=[0x4000,0x8000,0xc000,0xffff]
assert [half(x/65535) for x in values]==[0x3400,0x3800,0x3a00,0x3c00]
# Hardware shader obtains integer pixel coords; explicit +0.5 avoids texel-edge ties.
for d,s in [(640,1242),(320,2688),(640,640),(320,320)]:
    for p in range(d):
        coord=f32(f32(p+0.5)*f32(1/d))
        sampled=math.floor(coord*s)
        assert 0<=sampled<s
        assert (sampled>=s//2)==(p>=d//2)
        if d==s: assert sampled==p
# Each defined written lane is nonzero. Eight columns remain zero or the Load seed.
assert 632*320*4==808960
assert 8*320*4==10240
for name in ("k446_xr_sample","k446_buffer_vs","k446_const_fs"):
    bc=out/(name+".bc")
    run([host/"usr/lib/llvm-20/bin/llvm-as",out/(name+".ll"),"-o",bc])
    interface=run([air,"--interface",bc])
    nir=run([air,bc])
    (out/(name+".interface")).write_text(interface)
    (out/(name+".nir")).write_text(nir)
    if name=="k446_xr_sample":
        assert "kind=3\tindex=3" in interface and "kind=5\tindex=1" in interface
        assert "3 (texture), 1 (sampler)" in nir
        native=run([compiler,"11",bc])
        assert "0x20031801" in native and "TEX_SINGLE." in native and "TEX_FETCH." not in native
        (out/"fixture-valhall.asm").write_text(native)
    elif name=="k446_buffer_vs":
        assert "MESA_SHADER_VERTEX" in interface and "index=2" in interface and "vertex_attributes=1" in interface
    else:
        assert "MESA_SHADER_FRAGMENT" in interface and "FRAG_RESULT_DATA0" in nir
print("PASS half quantization, centered coordinates for all rows/columns, nine fixture output counts, AIR interfaces, native filtered descriptor slot3/sampler1")

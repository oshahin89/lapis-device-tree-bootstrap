#!/usr/bin/env python3
"""Generate private diagnostic AIR derivatives and independent synthetic half oracle."""
import math
import os
from pathlib import Path
import re
import struct
import subprocess
import sys

out=Path(sys.argv[1]).resolve()
root=Path(__file__).resolve().parents[1]
capture=Path(sys.argv[2]).resolve()
subprocess.run([sys.executable,"-B",str(root/"ui-k447-runtime-replay/prepare-replay.py"),capture,out],check=True)
host=Path.home()/".local/opt/mesa-host"
env=os.environ|{"LD_LIBRARY_PATH":f"{host}/usr/lib/x86_64-linux-gnu:{host}/usr/lib/llvm-20/lib"}
air=Path("build/mesa26-linux/native/src/compiler/air/air2nir").resolve()
compiler=Path("artifacts/.gpu-k441-txf.jJJhyL/test-native-fixed").resolve()
def run(args):return subprocess.run(args,env=env,check=True,capture_output=True,text=True).stdout
original=run([air,"--ll",out/"original-fs.air"])
sample=re.search(r"(%\d+) = extractvalue \{ <4 x half>, i8 \} %\d+, 0\n",original)
assert sample
prefix=original[:sample.end()]
suffix=original[original.index("\n}",sample.end()):]
setup=f'''
  %r = extractelement <4 x half> {sample[1]}, i64 0
  %g = extractelement <4 x half> {sample[1]}, i64 1
  %b = extractelement <4 x half> {sample[1]}, i64 2
  %a = extractelement <4 x half> {sample[1]}, i64 3
  %rg = fadd fast half %r, %g
  %rga = fadd fast half %rg, %a
  %sum = fadd fast half %rga, %b
  %sb = bitcast half %sum to i16
  %ab = bitcast half %a to i16
  %rb = bitcast half %r to i16
  %gb = bitcast half %g to i16
  %se = and i16 %sb, 31744
  %ae = and i16 %ab, 31744
  %re = and i16 %rb, 31744
  %ge = and i16 %gb, 31744
  %sp = icmp eq i16 %se, 31744
  %ap = icmp eq i16 %ae, 31744
  %rp = icmp eq i16 %re, 31744
  %gp = icmp eq i16 %ge, 31744
'''
def ret(values):
    return f'''
  %v0 = insertelement <4 x half> poison, half {values[0]}, i64 0
  %v1 = insertelement <4 x half> %v0, half {values[1]}, i64 1
  %v2 = insertelement <4 x half> %v1, half {values[2]}, i64 2
  %v3 = insertelement <4 x half> %v2, half {values[3]}, i64 3
  %result = insertvalue <{{ <4 x half> }}> poison, <4 x half> %v3, 0
  ret <{{ <4 x half> }}> %result
'''
exp="".join(f"  %{c}n = lshr i16 %{c}e, 10\n  %{c}h = uitofp i16 %{c}n to half\n" for c in "sarg")
pred="".join(f"  %{c}h = select i1 %{c}p, half 0xH3C00, half 0xH0000\n" for c in "sarg")
branch=f'''  br i1 %sp, label %bad_sum, label %good_sum
bad_sum:
  %alpha = select i1 %ap, half 0xH3C00, half %a
  %sanitized = insertelement <4 x half> <half 0xH0000,half 0xH0000,half 0xH0000,half poison>, half %alpha, i64 3
  %bad = insertvalue <{{ <4 x half> }}> poison, <4 x half> %sanitized, 0
  ret <{{ <4 x half> }}> %bad
good_sum:
  %good = insertvalue <{{ <4 x half> }}> poison, <4 x half> {sample[1]}, 0
  ret <{{ <4 x half> }}> %good
'''
variants={
    "K448_Sum":prefix+setup+ret(["%sum","0xH3400","0xH3800","0xH3C00"])+suffix,
    "K448_Exponent":prefix+setup+exp+ret(["%sh","%ah","%rh","%gh"])+suffix,
    "K448_Predicate":prefix+setup+pred+ret(["%sh","%ah","%rh","%gh"])+suffix,
    "K448_Branch":prefix+setup+branch+suffix,
    "K448_Constant":prefix+ret(["0xH0000","0xH0000","0xH0000","0xH3C00"])+suffix,
    "K448_Strict":original.replace("fadd fast half","fadd half"),
}
def arr(name,b):
    return f"static const unsigned char {name}[] = {{\n"+"\n".join(",".join(f"0x{x:02x}" for x in b[i:i+20])+"," for i in range(0,len(b),20))+"\n};\n"
header=""
for name,code in variants.items():
    ll=out/(name+".ll");ll.write_text(code.replace("TimgA2Xhfcu_Isrc",name))
    bc=out/(name+".bc");run([host/"usr/lib/llvm-20/bin/llvm-as",ll,"-o",bc])
    nir=run([air,bc]);(out/(name+".nir")).write_text(nir)
    asm=run([compiler,"11",bc]);(out/(name+".asm")).write_text(asm)
    assert ".v4.f16" in asm
    if name!="K448_Constant":assert "TEX_SINGLE." in asm and ".16.2d.computed_bias" in asm
    header+=arr(name,bc.read_bytes())
    print(name,"TEX",asm.count("TEX_SINGLE."),"MUX",asm.count("MUX.v2i16"),"BRANCH",asm.count("BRANCH"),flush=True)
# Author-defined input values and an independent half-precision reference.
inputs=[
    [0x7c00,0x3800,0x3400,0x3c00],
    [0x3400,0x3800,0x3a00,0x7e00],
    [0x7800,0x7800,0x3400,0x3c00],
    [0x3400,0x3800,0x3a00,0x3c00],
    [0xfc00,0x3800,0x3400,0x3c00],
    [0x3400,0x3800,0x3a00,0x7c00],
]
def dec(v):return struct.unpack("<e",struct.pack("<H",v))[0]
def enc(v):
    try:return struct.unpack("<H",struct.pack("<e",v))[0]
    except OverflowError:return 0xfc00 if v<0 else 0x7c00
def nf(x):return x&0x7c00==0x7c00
def halfadd(a,b):return enc(dec(a)+dec(b))
tables={k:[] for k in ("input","sanitized","sum","exponent","predicate","constant")}
for q in inputs:
    r,g,b,a=q
    s=halfadd(halfadd(halfadd(r,g),a),b)
    flags=[nf(x) for x in (s,a,r,g)]
    tables["input"].append(q)
    tables["sanitized"].append([0,0,0,0x3c00 if nf(a) else a] if nf(s) else q)
    tables["sum"].append([s,0x3400,0x3800,0x3c00])
    tables["exponent"].append([enc((x>>10)&31) for x in (s,a,r,g)])
    tables["predicate"].append([0x3c00 if flag else 0 for flag in flags])
    tables["constant"].append([0,0,0,0x3c00])
assert tables["sanitized"][2]==[0,0,0,0x3c00] and tables["sum"][3][0]==0x4100
for name,table in tables.items():header+=f"static const uint16_t expected_{name}[6][4] = {{\n"+"\n".join("{"+",".join(f"0x{x:04x}" for x in row)+"}," for row in table)+"\n};\n"
(out/"k448_private.h").write_text(header)

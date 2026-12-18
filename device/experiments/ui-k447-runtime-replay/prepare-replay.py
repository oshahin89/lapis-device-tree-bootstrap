#!/usr/bin/env python3
"""Build private exact replay inputs from the authenticated K446 capture, with a CPU geometry oracle."""
import hashlib
import math
import os
from pathlib import Path
import re
from runpy import run_path
import struct
import subprocess
import sys

capture,out=map(Path,sys.argv[1:3])
root=Path(__file__).resolve().parents[1]
extract=run_path(str(root/"ui-k446-xr-producer/extract-blobs.py"))
raw=capture.read_bytes()
assert len(raw)==4198400 and hashlib.sha256(raw).hexdigest()=="beae30be8e4236ba8318756755849a6b829e75834ab17745133da0138d4256ee"
log,wrap,flush=extract["decode"](capture)
assert not wrap and flush==397
all_records,valid=extract["parse"](log)
assert len(all_records)==27 and len(valid)==26
records={tuple(r["key"]):bytes(r["data"]) for r in valid}
def get(kind,key,name): return records[kind,key,name]
def buf(op,name): return get("BUF","7841a02",f"op{op}-{name}")
vs=get("AIR","120c80000","VfxU10Xh")
fs=get("AIR","120c803f0","TimgA2Xhfcu_Isrc")
assert vs==get("AIR","118bfcc00","VfxU10Xh")
assert b"constants=0 known=0" in get("META","120c803f0","TimgA2Xhfcu_Isrc")
assert b"constants=0 known=0" in get("META","120c80000","VfxU10Xh")
assert len(vs)==4304 and len(fs)==7280
def save(name,b):
    p=out/name
    with open(p,"xb",opener=lambda n,f:os.open(n,f,0o600)) as f:f.write(b)
    return p
def f32(x):return struct.unpack("<f",struct.pack("<f",x))[0]
def geometry(op,w):
    b=buf(op,"s0-b1")
    indices=struct.unpack("<"+"H"*(len(buf(op,"indices"))//2),buf(op,"indices"))
    assert max(indices)*48+40<=len(b)
    m=struct.unpack("<16f",buf(op,"s0-b2")[:64])
    t=struct.unpack("<4f",buf(op,"s0-b3")[:16])
    result=[]
    for i in range(max(indices)+1):
        position=struct.unpack_from("<4f",b,48*i)
        uv=struct.unpack_from("<2f",b,48*i+16)
        color=struct.unpack_from("<4e",b,48*i+32)
        assert color==(1.,)*4
        clip=tuple(sum(m[c*4+r]*position[c] for c in range(4)) for r in range(4))
        assert clip[3]==1 and clip[2]==0
        x=(1+clip[0])*w/2;y=(1-clip[1])*w/2
        u=uv[0]*t[0]+t[2];v=uv[1]*t[1]+t[3]
        result.append((x,y,u,v))
    return indices,result
def raster(indices,vertices,w,source):
    grid=[255]*(w*w)
    for i in range(0,len(indices),3):
        a,b,c=(vertices[j] for j in indices[i:i+3])
        area=(b[1]-c[1])*(a[0]-c[0])+(c[0]-b[0])*(a[1]-c[1])
        assert area!=0
        for y in range(max(0,math.floor(min(a[1],b[1],c[1]))),min(w,math.ceil(max(a[1],b[1],c[1])))):
            for x in range(max(0,math.floor(min(a[0],b[0],c[0]))),min(w,math.ceil(max(a[0],b[0],c[0])))):
                qx=x+.5;qy=y+.5
                u=((b[1]-c[1])*(qx-c[0])+(c[0]-b[0])*(qy-c[1]))/area
                v=((c[1]-a[1])*(qx-c[0])+(a[0]-c[0])*(qy-c[1]))/area
                z=1-u-v
                if min(u,v,z)<-1e-7: continue
                if source:
                    sx=(u*a[2]+v*b[2]+z*c[2])*1242
                    sy=(u*a[3]+v*b[3]+z*c[3])*2688
                    # Choose source boundaries on which neither nearest nor linear footprints straddle.
                    left=math.floor(sx-.5);top=math.floor(sy-.5)
                    bands={(int(xx>=622)+2*int(yy>=1700)) for xx in (left,left+1) for yy in (top,top+1)}
                    assert len(bands)==1
                    color=bands.pop()
                    assert grid[y*w+x] in (255,color)
                else:color=0
                grid[y*w+x]=color
    return grid
idx,verts=geometry(16,192)
grid=raster(idx,verts,192,True)
assert [(i%192,i//192) for i,v in enumerate(grid) if v!=255]==[(x,0) for x in range(126,152)]
idx2,verts2=geometry(17,256)
assert raster(idx2,verts2,256,False).count(0)==65536
print("PASS exact index ranges: op16 0..15, op17 0..3; CPU covered 26 and 65536 pixels")
# Exact binding ranges; preserve original offsets in the replay buffer.
pieces={
    "replay_vertices":buf(16,"s0-b1")[:16*48],
    "replay_matrix":buf(16,"s0-b2")[:64],
    "replay_texmatrix":buf(16,"s0-b3")[:16],
    "replay_uniform":buf(16,"s1-b1")[:272],
    "replay_bias":buf(16,"s1-b2")[:4],
    "replay_indices":buf(16,"indices"),
    "replay_coverage":bytes(grid),
}
assert struct.unpack("<f",pieces["replay_bias"])==(-16.,)
# Compare overlaps in the captured arenas before using only required ranges.
offsets={"s0-b1":43616,"s0-b2":43552,"s0-b3":43536,"s1-b1":43248,"s1-b2":43520,"indices":44384}
for a,aa in offsets.items():
    for b,bb in offsets.items():
        ba,bc=buf(16,a),buf(16,b); start=max(aa,bb);end=min(aa+len(ba),bb+len(bc))
        if start<end:assert ba[start-aa:end-aa]==bc[start-bb:end-bb],(a,b)
host=Path.home()/".local/opt/mesa-host"
env=os.environ|{"LD_LIBRARY_PATH":f"{host}/usr/lib/x86_64-linux-gnu:{host}/usr/lib/llvm-20/lib"}
air=Path("build/mesa26-linux/native/src/compiler/air/air2nir").resolve()
def run(args):return subprocess.run(args,env=env,check=True,capture_output=True,text=True).stdout
vpath=save("original-vs.air",vs);fpath=save("original-fs.air",fs)
ll=run([air,"--ll",fpath])
# Derived diagnostics only. Keep the original two blobs byte-for-byte unchanged.
sample=re.search(r"(%\d+) = .*?call \{ <4 x half>, i8 \} @air\.sample_texture_2d\.v4f16\([^\n]+",ll)
assert sample and "i1 false, float" in sample[0]
lod0,count=re.subn(r"i1 false, float %\d+, float 0x0000000000000000", "i1 true, float 0.000000e+00, float 0x0000000000000000",ll,count=1)
assert count==1
value=re.search(rf"(%\d+) = extractvalue \{{ <4 x half>, i8 \}} {sample[1]}, 0",ll)[1]
raw_sample,count=re.subn(r"  ret <\{ <4 x half> \}> %\d+",f"  %replay_raw = insertvalue <{{ <4 x half> }}> poison, <4 x half> {value}, 0\n  ret <{{ <4 x half> }}> %replay_raw",ll,count=1)
assert count==1
for name,code in [("K447_IsrcLod0",lod0),("K447_IsrcRaw",raw_sample)]:
    text=code.replace("TimgA2Xhfcu_Isrc",name)
    path=save(name+".ll",text.encode())
    bc=out/(name+".bc")
    run([host/"usr/lib/llvm-20/bin/llvm-as",path,"-o",bc])
    pieces[name]=bc.read_bytes()
    nir=run([air,bc]);save(name+".nir",nir.encode())
    assert ("txl" if name.endswith("Lod0") else "txb") in nir
pieces["replay_vs"]=vs;pieces["replay_fs"]=fs
# Audit the exact captured fragment machine instructions, not a regenerated variant.
disasm=save("disasm.c",b'''#include <stdbool.h>\n#include <stdio.h>\nextern void disassemble_valhall(FILE*,const void*,size_t,bool);\nint main(int argc,char**argv){if(argc!=2)return 2;FILE*f=fopen(argv[1],"rb");if(!f)return 1;unsigned char b[32768];size_t n=fread(b,1,sizeof b,f);if(!feof(f)||n%8)return 1;fclose(f);disassemble_valhall(stdout,b,n,true);return 0;}\n''')
exe=out/"disasm"
subprocess.run(["cc",disasm,"build/mesa26-linux/native/src/panfrost/compiler/bifrost/valhall/libpanfrost_valhall_disasm.a","-o",exe],check=True)
for key,name in (("fff1cd00","TimgA2Xhfcu_Isrc"),("fff64400","TimgA2Xhfcu_IsrcCcl")):
    b=get("ISA",key,name); assert len(b)==384
    path=save(key+".isa",b)
    asm=run([exe,path]);save(key+".asm",asm.encode())
    assert "TEX_SINGLE" in asm and ".16.2d.computed_bias" in asm and "BLEND" in asm and ".v4.f16" in asm
    assert "0x20031800" in asm
compiler=Path("artifacts/.gpu-k441-txf.jJJhyL/test-native-fixed").resolve()
for name in ("original-fs.air","K447_IsrcLod0.bc","K447_IsrcRaw.bc"):
    asm=run([compiler,"11",out/name])
    save(name+".recompiled.asm",asm.encode())
    assert "0x20031800" in asm and "TEX_SINGLE." in asm and ".v4.f16" in asm
    assert (".16.2d.zero" in asm) == ("Lod0" in name)
    assert ("LSHIFT_AND.v2i16" in asm) != ("Raw" in name)
# Independent expected quantization of calibrated inputs and exact retained coverage.
assert [int.from_bytes(struct.pack("<e",v/65535),"little") for v in (0x100,0x180,0x200,0xffff)]==[0x1c00,0x1e00,0x2000,0x3c00]
assert [int.from_bytes(struct.pack("<e",v/65535),"little") for v in (0x4000,0x8000,0xc000)]==[0x3400,0x3800,0x3a00]
# Private header, never tracked. Only compact required vertex/buffer bytes and verified modules.
def arr(name,b):
    return f"static const unsigned char {name}[] = {{\n"+"\n".join(",".join(f"0x{x:02x}" for x in b[i:i+20])+"," for i in range(0,len(b),20))+"\n};\n"
save("replay_data.h",("/* Private capture-derived input. Never publish. */\n"+"".join(arr(n,b) for n,b in pieces.items())).encode())
print("PASS original AIR, derived explicit-LOD/raw-sample controls, capture ISA texture3/sampler0 and FP16 output")

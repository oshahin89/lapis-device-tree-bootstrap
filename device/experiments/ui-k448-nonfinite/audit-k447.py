#!/usr/bin/env python3
"""Verify K447 private log, mismatch accounting, native address joins and early provenance."""
from collections import Counter
import hashlib
from pathlib import Path
import re
from runpy import run_path
import sys
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
p=Path(sys.argv[1]);raw=p.read_bytes()
assert len(raw)==4198400 and hashlib.sha256(raw).hexdigest()=="445daee42d468852ebe0c6ea16d448081d9e9e4af39ba3c1e9ff16348007b135"
retained=run_path(str(root/"ui-k439-display/read-retained.py"))["decode"]
total,flushes,slots=retained(raw);assert (total,flushes)==(3651094,460)
assert slots[29]=="K447 spawn=000 wait=fff time=000 signal=000 init=000 setup=000"
assert slots[30]=="K447 done=fff pass=dff"
assert slots[27]=="groups create=15 destroy=14 retired=0 tail=236 recycled=363" and 28 not in slots
display=run_path(str(root/"ui-k439-display/audit-k438.py"))
log,wrapped,flush=display["decode"](p);assert not wrapped and flush==460
assert log.count("SBIconScrollView")==5
for i in range(12):
    mask=36864 if i in (7,9,10) else 26
    change=18408 if i==9 else mask
    bad=73824 if i==9 else 0
    nf=18432 if i==10 else 0
    assert slots[11+i]==f"xr={i} src=0 cover={mask} change={change} bad={bad} keep=0 nf={nf} lanes=147456"
    assert f"K447 EXIT case={i} spawn=0 wait=1 status={256 if i==9 else 0} timeout=0" in log
# Every expected case9 lane differs from Load seed 0x3000; unchanged pixels
# account exactly for all bad lanes. Thus no extra mismatches in changed pixels.
assert (36864-18408)*4==73824
first=re.findall(r"K447 BAD case=9 xy=(\d+),(\d+) k=(\d+) got=(\w+) want=(\w+)",log)
assert len(first)==12 and first[0]==("128","0","0","3000","0000") and all(r[3]=="3000" for r in first)
extract=run_path(str(root/"ui-k446-xr-producer/extract-blobs.py"))
all_blobs,valid=extract["parse"](log)
assert len(all_blobs)==70 and len(valid)==69
assert [r["key"] for r in all_blobs if r not in valid]==[("ISA","ffff8580","op9-stage0")]
b={tuple(r["key"]):r for r in valid}
fs9=b["ISA","ffff8400","op9-stage1"];fs10=b["ISA","ffff8400","op10-stage1"]
assert fs9["size"]==384 and fs9["tag"]==0x4157a3ae
assert fs10["size"]==256 and fs10["tag"]==0x48532a02
assert fs9["data"]==b["ISA","ffff8400","op7-stage1"]["data"]==b["ISA","fff18900","op22-stage1"]["data"]
# Disassemble the exact selected bytes privately, without substituting a compiled control.
with tempfile.TemporaryDirectory() as tmp:
    tmp=Path(tmp)
    c=tmp/"decode.c"
    c.write_text("""#include <stdbool.h>
#include <stdio.h>
extern void disassemble_valhall(FILE*,const void*,size_t,bool);
int main(int argc,char**argv){if(argc!=2)return 2;FILE*f=fopen(argv[1],"rb");if(!f)return 1;unsigned char b[4096];size_t n=fread(b,1,sizeof b,f);if(!feof(f)||n%8)return 1;fclose(f);disassemble_valhall(stdout,b,n,true);return 0;}
""")
    exe=tmp/"decode"
    subprocess.run(["cc",c,"build/mesa26-linux/native/src/panfrost/compiler/bifrost/valhall/libpanfrost_valhall_disasm.a","-o",exe],check=True)
    for i,f in ((9,fs9),(10,fs10)):
        binary=tmp/f"case{i}.bin";binary.write_bytes(f["data"])
        asm=subprocess.run([exe,binary],capture_output=True,text=True,check=True).stdout
        assert ".16.2d.computed_bias" in asm and ".v4.f16" in asm
        assert ("0x20031800" in asm if i==9 else "MOV.i32 r0, u3.w1" in asm)
        assert ("FADD.v2f16" in asm)==(i==9)
        assert asm.count("MUX.v2i16")== (3 if i==9 else 0)
        assert "ATEST" in asm and "blend_descriptor_0" in asm

for i,vs in ((9,"ffff8580"),(10,"ffff8500")):
    c=1262776320+i
    assert f"K447 REPLAYKEY case={i} c={c}" in log
    assert f"K446 NATIVE c={c} op={i} vs={vs} fs=ffff8400" in log
    assert f"K446 BLEND c={c} op={i} rt=0 independent=1 enable=0 mask=f" in log
    assert f"K446 BLEND c={c} op={i} rt=1 independent=1 enable=0 mask=0" in log
    assert f"K446 SAMP c={c} op={i} slot=0 min=0 mag=0 mip=2 wrap=2/2/2 norm=1" in log
grids=re.findall(r"K447 XRGRID c=(\d+) sid=(\d+) tag=(\w+) n=144 rgb_min=(\d+) rgb_max=(\d+) zero=(\d+) le512=(\d+) alpha0=(\d+)",log)
assert grids[0]==("69301664","1","f3221845","0","0","144","144","0")
assert sum(g[1:]==("1","f3221845","0","0","144","144","0") for g in grids)==8
assert sum(g[1:]==("3","58aa581b","69","393","0","144","0") for g in grids)==17
assert sum(g[5]=="142" for g in grids)==3
# Existing full-plane logger hashes exactly stride*height bytes (including padding).
# Calibrate opaque RGB0/Affff and zero row padding with its actual 64-bit seed.
row=(b"\0"*6+b"\xff"*2)*1242+b"\0"*48
value=1469598103934665603
for _ in range(2688):
    for byte in row:value=((value^byte)*1099511628211)&0xffffffffffffffff
assert f"{value:016x}"=="8e78861b3ddf4d83"
assert "time 39022898 sid 1" in log and "time 69424406 sid 1" in log
assert re.search(r"XR IOSurface full 3 time 69424406 sid 1 .* hash 8e78861b3ddf4d83 center ffff000000000000",log)
# Three 4x4 RGBA16F samples from the prior post-fence diagnostic.
tag=2166136261
for _ in range(384):tag=(tag*16777619)&0xffffffff
assert tag==0x25e26bc5
assert re.search(r"tl: Z k234 dst 3 .* c 80901964 .* fmt 115 .* status 0 tag 25e26bc5",log)
assert "tl: K c 69301664 d 69327759 f 1 r 0 fail 0 ops 2 subs 0" in log
assert "content submit c 76419065 op 3 batch 1 group 1 seq 6 result 0" in log
assert "content submit c 78815816 op 6 batch 1 group 1 seq 7 result 0" in log
assert "content submit c 80901964 op 154 batch 23 group 1 seq 32 result 0" in log
assert "tl: X sid 1 c 136694893" in log
joins=list(display["join"](log));counts=Counter(v for _,v in joins)
assert len(joins)==65
assert counts["1","f3221845","845c3305","845c3305","0"]==27
assert counts["3","58aa581b","23c1cb91","23c1cb91","0"]==29
print("PASS capture, twelve terminal outcomes, all bad lanes accounted for by unchanged case9 pixels")
print("PASS 69/70 blobs, exact selected original FS identity finite/fullscreen/live, distinct raw FS; case9 VS corrupt")
print("PASS 8 black/17 dim/3 sparse-exception grids, calibrated full-plane opaque black hash, 65 exact swap joins")

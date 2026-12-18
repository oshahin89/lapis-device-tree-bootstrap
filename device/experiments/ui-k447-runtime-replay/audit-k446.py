#!/usr/bin/env python3
"""Audit the real K446 capture without publishing any shader data or private pointers."""
from collections import Counter
import hashlib
from pathlib import Path
import re
from runpy import run_path
import struct
import sys

root=Path(__file__).resolve().parents[1]
p=Path(sys.argv[1]); raw=p.read_bytes()
assert len(raw)==4198400 and hashlib.sha256(raw).hexdigest()=="beae30be8e4236ba8318756755849a6b829e75834ab17745133da0138d4256ee"
records=run_path(str(root/"ui-k439-display/read-retained.py"))["decode"]
total,flushes,slots=records(raw)
assert (total,flushes)==(3944375,397)
assert slots[29]=="K446 spawn_fail=000 wait=1ff time=000 signal=000 init=000"
assert slots[30]=="K446 done=1ff pass=1ff"
assert slots[27]=="groups create=12 destroy=11 retired=0 tail=324 recycled=273" and 28 not in slots
display=run_path(str(root/"ui-k439-display/audit-k438.py"))
log,wrapped,flush=display["decode"](p)
assert not wrapped and flush==397 and log.count("SBIconScrollView")==571
for i in range(9):
    assert re.fullmatch(rf"fixture={i} source_bad=0 producer_bad=0 consumer_bad=0 nz=\d+/\d+ lanes=819200",slots[11+i])
    assert f"K446 EXIT xr={i} spawn=0 wait=1 status=0 timeout=0" in log
    for j in (0,1):assert re.search(rf"K446 RESULT case={i} stage={j} mismatch=0 nz=\d+ lanes=819200",log)
assert len(re.findall(r"K446 RESULT case=",log))==18
extract=run_path(str(root/"ui-k446-xr-producer/extract-blobs.py"))
all_blobs,valid=extract["parse"](log)
assert len(all_blobs)==27 and len(valid)==26
bad=[b for b in all_blobs if b not in valid]
assert [b["key"] for b in bad]==[("ISA","fffe4000","VfxU10Xh")]
lookup={tuple(b["key"]):b for b in valid}
for key,size in ((("AIR","120c80000","VfxU10Xh"),4304),(("NIR","120c80000","VfxU10Xh"),2744),
                 (("AIR","120c803f0","TimgA2Xhfcu_Isrc"),7280),(("NIR","120c803f0","TimgA2Xhfcu_Isrc"),1648),
                 (("AIR","118bfcff0","TimgA2Xhfcu_IsrcCcl"),7488),(("NIR","118bfcff0","TimgA2Xhfcu_IsrcCcl"),1937)):
    assert lookup[key]["size"]==size
assert lookup["ISA","fff1cd00","TimgA2Xhfcu_Isrc"]["tag"]==0x4157a3ae
for op,vs,fs in ((16,"fff1cb00","fff1cd00"),(17,"fff64580","fff64400")):
    assert f"K446 NATIVE c=126097922 op={op} vs={vs} fs={fs}" in log
    assert re.search(rf"K446 SAMP c=126097922 op={op} slot=0 min=1 mag=1 mip=2 wrap=2/2/2 norm=1 lod=0/3.40282e\+38 bias=0",log)
    assert all(re.search(rf"K446 ATTR c=126097922 op={op} attr={i} slot=1 format={fmt} off={off} stride=48",log)
               for i,fmt,off in ((0,24,0),(1,22,16),(2,56,32)))
    for name in ("s0-b1","s0-b2","s0-b3","s1-b1","s1-b2","indices"):
        assert ("BUF","7841a02",f"op{op}-{name}") in lookup
    assert struct.unpack_from("<f",lookup["BUF","7841a02",f"op{op}-s1-b2"]["data"])[0]==(-16 if op==16 else 0)
assert re.search(r"K446 VIEW c=126097922 op=16 slot=3 bo=62 gen=0 fmt=60 mip=0-0 layer=0-0 swizzle=0/1/2/3",log)
assert re.search(r"K446 VIEW c=126097922 op=17 slot=3 bo=563 gen=7 fmt=56",log)
assert re.search(r"K445 BO c=126097922 op=17 role=rt slot=0 .* bo=481 gen=10",log)
joins=list(display["join"](log))
assert len(joins)==55
counts=Counter(v for _,v in joins)
def tag(words):
    value=2166136261
    for word in words:value=((value^word)*16777619)&0xffffffff
    return f"{value:08x}"
xr_black=tag([0,0xffff0000]*144)
bgra_black=tag([0xff000000]*144)
assert xr_black=="f3221845" and bgra_black=="845c3305"
assert counts["1",xr_black,bgra_black,bgra_black,"0"]==24
assert counts["3","35e818e6","c8dcff96","d7499170","0"]==21
assert joins[0][0][1]=="5" and joins[0][0][2]=="69983544"
print("PASS size/header/hash, no wrap, 9 exits, 18 full comparisons = 14,745,600 matching lanes")
print("PASS 26/27 complete blobs; sole invalid VS fffe4000, selected VS addresses unrepresented")
print("PASS exact FS variant address joins, sampler0, indexed buffer records, 55 display joins")

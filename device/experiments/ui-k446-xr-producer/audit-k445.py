#!/usr/bin/env python3
"""Independently verify the two private K445 captures and exact sampled joins."""
import argparse
import hashlib
import re
from pathlib import Path
from runpy import run_path

root=Path(__file__).resolve().parents[1]
retained=run_path(str(root/"ui-k439-display/read-retained.py"))["decode"]
display=run_path(str(root/"ui-k439-display/audit-k438.py"))
PIX=re.compile(r"K445 PIX c=(\d+) op=(\d+) role=([\w-]+) mip=(\d+) fmt=(\d+) extent=(\d+)x(\d+) rect=([\d,]+) full=(\d+) sampled=(\d+) nz=(\d+) color=(\d+) alpha=(\d+) errors=(\d+) tag=(\w+)")

def audit(path,active):
    raw=path.read_bytes()
    sha="56684540062d82a2f41f5db8c3d97a24fae4f6555f4aa3e4a9ff0894ee10f263" if active else "b7b744c3f4210fc9c7ddee80e0aa0138fa6ab18ca4a0c0502707a7fa07a9d5da"
    assert len(raw)==4198400 and hashlib.sha256(raw).hexdigest()==sha
    total,flushes,records=retained(raw)
    assert (total,flushes)==((3575495,423) if active else (3577685,411))
    log,wrapped,decoded=display["decode"](path)
    assert not wrapped and decoded==flushes and log.count("SBIconScrollView")== (396 if active else 577)
    c=125074939 if active else 129052111
    middle,mg,blur,bg=(331,5,209,7) if active else (684,3,750,1)
    for op in (4,5):
        assert f"K445 OP c={c} op={op} kind=3 shader=VfxU10Xh(37)+TimgA2Xhfcu_Isrc(21)" in log
        assert re.search(rf"K445 BO c={c} op={op} role=fs slot=3 .* bo=63 gen=0 mip=0 layer=0 plane=0 fmt=60 pitch=9984",log)
        assert re.search(rf"K445 BO c={c} op={op} role=rt slot=0 .* bo={middle} gen={mg} mip=0 layer=0 plane=0 fmt=56 pitch=5120",log)
    assert f"K445 OP c={c} op=6 kind=3 shader=VfxU10Xh(37)+TimgA2Xhfcu_IsrcCcl(26)" in log
    assert re.search(rf"K445 BO c={c} op=6 role=fs slot=3 .* bo={middle} gen={mg}",log)
    assert re.search(rf"K445 BO c={c} op=6 role=rt slot=0 .* bo={blur} gen={bg}",log)
    assert records[27]=="groups create=2 destroy=2 retired=0 tail=776 recycled=35"
    assert 28 not in records
    touch=sorted(map(int,re.findall(r"tl: UIKit sendEvent enter \d+ at (\d+)",log)))
    print(path.name,"header OK, payload",total,"flushes",flushes,"touch bracket",
          max(t for t in touch if t<c),min(t for t in touch if t>c))
    joins=list(display["join"](log))
    print("exact swapwait/swap/present joins",len(joins))
    if not active:
        assert not PIX.search(log)
        return
    pix={(int(m[2]),m[3]):m for m in PIX.finditer(log) if int(m[1])==c}
    def check(op,role,sample,nz,full,tag=None):
        m=pix[op,role]
        assert tuple(map(int,(m[9],m[10],m[11],m[12],m[13],m[14])))==(full,sample,nz,nz,nz,0)
        if tag: assert m[15]==tag
    assert "op=4 clear=01 load_dc=02 store_dc=02" in log and "op=5 clear=00 load_dc=00 store_dc=02" in log
    for op in (4,5):
        check(op,"producer-input-base",8694,8694,0,"c5b7706f")
        check(op,"producer-after",204800,0,1,"1b309dc5")
    check(6,"producer-input-base",204800,0,1)
    check(6,"producer-after",5376,0,0)
    for op,n in enumerate((73728,18432,4608,1152,288),7):
        check(op,"blur-output",n,0,1)
    for op,n,full,tag in ((14,31248,1,"03e4e645"),(18,8288,0,"415dcce9")):
        check(op,"XR-before",n,n,full,tag); check(op,"XR-after",n,n,full,tag)
    for op,batch,seq in ((4,3,1594),(5,4,1595)):
        assert f"content submit c {c} op {op} batch {batch} group 1 seq {seq} result 0" in log
        assert f"content fence c {c} op {op} group 1 seq {seq} result 0" in log
    assert f"tl: X sid 1 c {c} d 125250302 at 125250302 end 125250328 pitch 9984 status 0 seed 1/1 tag befa6f13" in log
    assert any(m[1]=="366" and v==("1","befa6f13","fb9a7e66","d228a536","0") for m,v in joins)
    print("Full 640x320 mip0 zero twice; nonzero source samples; all five later full mip outputs zero")
    print("XR handoff verified, later swap 366 has same sampled tag as earlier swap 348; frame identity ambiguous")

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("producer",type=Path)
    parser.add_argument("readback",type=Path)
    args=parser.parse_args()
    audit(args.producer,False)
    audit(args.readback,True)

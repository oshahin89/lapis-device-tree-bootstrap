#!/usr/bin/env python3
"""Verify K443 controls, compare independent spatial predictions, join live attachments."""
import argparse
import hashlib
from pathlib import Path
import re
from runpy import run_path

root=Path(__file__).resolve().parents[1]
retained=run_path(str(root/"ui-k439-display/read-retained.py"))["decode"]
decode=run_path(str(root/"ui-k439-display/audit-k438.py"))["decode"]
oracle=run_path(str(Path(__file__).with_name("spatial-oracle.py")))


def main(path):
    data=path.read_bytes()
    assert len(data)==4198400 and hashlib.sha256(data).hexdigest()=="3dd0e68e1978086ce1b8914502be7df46a896221fc2de4460d11e5c6755507de"
    total,flushes,rows=retained(data)
    assert (total,flushes)==(3728720,430) and 28 not in rows
    log,wrapped,count=decode(path)
    assert not wrapped and count==flushes
    modes=["--mip-fetch","--mip-fetch-repeat","--mip-fetch-reverse","--mip-chain",
           "--filtered-full-range","--filtered-rebase","--filtered-chain",
           "--lod-12","--lod-13","--lod-14","--lod-15","--lod-16",
           "--native-control","--store-only","--rt2-bgra","--rt2-xr"]
    for i,mode in enumerate(modes):
        status=256 if i in (4,5) else 11 if i==6 else 0
        assert re.fullmatch(rf"mode={mode} spawn=0 wait=1 status={status} timeout=0 sec=\d+",rows[8+i])
    for value in ("K442 ORIGINAL fetch near=0 lod0-2-pass-mask=7",
                  "K443 SEQUENCE result reverse=0 mask=1f","K443 SEQUENCE result reverse=1 mask=1f",
                  "K442 ORIGINAL chain record=29 near=0 distinct-split/batched alias-split/batched-mask=f",
                  "K443 VIEW CONTRACT attachment=1 other=1 base=1 retained=1"):
        assert value in log,value
    assert rows[29]=="rebase mask=00 view-contract=1" and 30 not in rows
    assert rows[27]=="groups create=19 destroy=18 retired=0 tail=131 recycled=483"
    print("PASS 16 outcomes, original and repeated fetch, chain, native view contract")
    levels=[oracle["uniform"](32,.125),oracle["uniform"](16,.25),oracle["uniform"](8,.5)]
    expected=[]
    for i,lod in enumerate((0,1,2,1.5)):
        grid=oracle["grid"](levels,lod)
        center=oracle["word"](grid[8][8])
        corner=oracle["word"](grid[0][0])
        bad=4*sum(v!=grid[8][8] for row in grid for v in row)
        expected.append((f"{center:04x}",f"{corner:04x}",str(bad)))
    for label,want in (("full-range",expected),("rebase",expected[1:]*2)):
        actual=re.findall(rf"K442 PIX {label} mip=0 center=(\w+) corner=(\w+) expected=\w+/\w+ tested=1024 bad=(\d+)",log)
        assert actual==want,(label,actual,want)
        print(label,"observed center/corner/old mismatches exactly predicted",actual)
    assert "K442 CHAIN alias=0 split=0 discard=1\nexec: lapis_content_test[374] ends by signal 11" in log
    assert "Failed to send exception EXC_CORPSE_NOTIFY" in log
    assert sum("SBIconScrollView" in l for l in log.splitlines())==516
    touch=sorted(int(x) for x in re.findall(r"tl: UIKit sendEvent enter \d+ at (\d+)",log))
    for commit,bo,gen,ops in ((79254271,87,1,range(76,79)),(126186076,731,4,range(23,28))):
        for i,op in enumerate(ops):
            assert re.search(rf"K443 LOD c={commit} op={op} texture=3 sampler=1 .* value={i}\b",log)
            assert re.search(rf"K442 RT c={commit} op={op} slot=0 res=\S+ bo={bo} gen={gen} level={i+1} layer=0-0",log)
            assert re.search(rf"K442 SAMP c={commit} op={op} slot=1 mip=0 clamp=0/65504 min=1 mag=1 bias=0",log)
        view=re.search(rf"K442 VIEW c={commit} op=\d+ slot=3 res=(\S+) view=\S+ bo={bo} gen={gen}",log)
        assert view
        for m in re.finditer(rf"content rt c {commit} batch (\d+) index (\d+) resource (\S+) level (\d+)",log):
            if m[3]!=view[1]:continue
            submit=re.search(rf"content submit c {commit} op (\d+) batch {m[1]} group (\d+) seq (\d+) result 0",log)
            assert submit and re.search(rf"content fence c {commit} op \d+ group {submit[2]} seq {submit[3]} result 0\b", log)
            print("commit",commit,"BO",bo,"mip",m[4],"batch",m[1],"trigger",submit[1],"sequence",submit[3])
    c=126186076
    print("Later commit bracketed by UIKit events",max(t for t in touch if t<c),min(t for t in touch if t>c))
    print("CPU requests identified; actual GPU-consumed LOD and intermediate pixels remain unknown.")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture",type=Path)
    main(p.parse_args().capture)

#!/usr/bin/env python3
"""Verify K442 retained and raw results and inspect the two live chains."""
import argparse
from collections import Counter
import hashlib
from pathlib import Path
import re
from runpy import run_path

root = Path(__file__).resolve().parents[1]
retained = run_path(str(root / "ui-k439-display/read-retained.py"))["decode"]
decode = run_path(str(root / "ui-k439-display/audit-k438.py"))["decode"]
VIEW = re.compile(r"K442 VIEW c=(\d+) op=(\d+) slot=(\d+) res=(\S+) view=\S+ bo=(\d+) gen=(\d+) .*?mip=(\d+)-(\d+) layer=(\d+)-(\d+) .*?alias=(\w+)")
RT = re.compile(r"K442 RT c=(\d+) op=(\d+) slot=(\d+) res=(\S+) bo=(\d+) gen=(\d+) level=(\d+) layer=(\d+)-(\d+) fmt=(\d+)")
BATCH_RT = re.compile(r"content rt c (\d+) batch (\d+) index (\d+) resource (\S+) level (\d+)")
SUBMIT = re.compile(r"content submit c (\d+) op (\d+) batch (\d+) group (\d+) seq (\d+) result (-?\d+)")
FENCE = re.compile(r"content fence c (\d+) op (\d+) group (\d+) seq (\d+) result (-?\d+)")


def main(path):
    data=path.read_bytes()
    assert len(data)==4198400 and hashlib.sha256(data).hexdigest()=="933c798c9856bd3d2fdb33f3bb9d98491d437840e2ed5bbbc125102600ac46d0"
    total,flushes,rows=retained(data)
    assert (total,flushes)==(3288370,398)
    log,wrapped,_=decode(path)
    assert not wrapped and 28 not in rows
    modes=["--mip-fetch","--mip-chain","--filtered-rebase","--filtered-chain",
           "--lod-12","--lod-13","--lod-14","--lod-15","--lod-16",
           "--native-control","--store-only","--rt2-bgra","--rt2-xr"]
    failed={"--mip-fetch","--filtered-rebase","--filtered-chain"}
    for i, mode in enumerate(modes):
        assert re.fullmatch(rf"mode={mode} spawn=0 wait=1 status={256 if mode in failed else 0} timeout=0 sec=\d+",rows[8+i])
    assert rows[29].endswith("mask=00") and rows[30].endswith("mask=00")
    assert "K442 ORIGINAL fetch near=0 lod0-2-pass-mask=6" in log
    assert "MIP FAIL stage=fetch level=0 pixel=0,0 lane=0 actual=0 expected=0x3120" in log
    assert "K442 ORIGINAL chain record=29 near=0 distinct-split/batched alias-split/batched-mask=f" in log
    for mode in ("--filtered-rebase","--filtered-chain"):
        child=log.split("LAPIS ISOLATED BEGIN "+mode+"\n",1)[1].split("LAPIS ISOLATED EXIT",1)[0]
        assert "a texture view is not served" in child and "K442 PIX" not in child
    print("PASS complete capture, 10 successful children, 3 failed, original fetch 6, chain f")
    print("Both filtered masks zero at unsupported view setup, no filtered pixel observations")
    views=list(VIEW.finditer(log))
    assert len(views)==73
    assert sum("SBIconScrollView" in line for line in log.splitlines())==362
    touch=re.search(r"tl: UIKit sendEvent enter \d+ at (\d+)",log)
    assert touch and int(touch[1])==124017982
    print("First retained UIKit touch timestamp",touch[1],"microseconds")
    joined=Counter()
    for commit,bo in (("79596826","84"),("105101709","180")):
        selected=[v for v in views if (v[1],v[3],v[5],v[6])==(commit,"3",bo,"1")]
        for v in selected:
            rt=[r for r in RT.finditer(log) if r[1]==commit and r[2]==v[2] and r[5]==bo and r[6]=="1"]
            if rt:
                print("commit",commit,"op",v[2],"bo",bo,"view",v[7]+"-"+v[8],
                      "attachment",[(r[3],r[7]) for r in rt])
            else:
                print("commit",commit,"consumer op",v[2],"bo",bo)
        resource=selected[0][4]
        for r in BATCH_RT.finditer(log):
            if r[1]!=commit or r[4]!=resource:
                continue
            submit=[s for s in SUBMIT.finditer(log) if s[1]==commit and s[3]==r[2] and s[6]=="0"]
            for s in submit:
                done=any(f[1]==commit and (f[3],f[4],f[5])==(s[4],s[5],"0") for f in FENCE.finditer(log))
                joined[commit]+=done
                print("physical attachment level",r[5],"batch",r[2],"flush trigger",s[2],"sequence",s[5],"completed witness",done)
    print("Completed attachment/submission joins",dict(joined))
    print("Actual GPU-selected LOD and intermediate pixels remain unknown.")


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture",type=Path)
    main(parser.parse_args().capture)

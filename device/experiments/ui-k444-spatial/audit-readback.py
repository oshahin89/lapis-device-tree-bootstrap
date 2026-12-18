#!/usr/bin/env python3
"""Verify bounded readback word streams and compare consecutive producer/consumer tiles."""
import argparse
from collections import defaultdict
from pathlib import Path
import re
from runpy import run_path

root=Path(__file__).resolve().parents[1]
decode=run_path(str(root/"ui-k439-display/audit-k438.py"))["decode"]
HEADER=re.compile(r"K444 RB c=(\d+) op=(\d+) role=([\w-]+) res=(\S+) sid=(\d+) fmt=(\d+) mip=(\d+) extent=(\d+)x(\d+) rect=(\d+),(\d+),(\d+),(\d+) rc=(-?\d+) tag=([0-9a-f]{8})")
WORDS=re.compile(r"K444 RW ([\w-]+) (\d+) (\d+) ((?:[0-9a-f]{4} ?)+)$")


def parse(log):
    records=[]
    pending=None
    for line in log.splitlines():
        header=HEADER.search(line)
        if header:
            pending={"header":header.groups(),"words":[]}
            records.append(pending)
            continue
        row=WORDS.search(line)
        if row and pending and row[1]==pending["header"][2]:
            if int(row[3])!=len(pending["words"]):
                pending=None
                continue
            pending["words"].extend(int(x,16) for x in row[4].split())
    valid=[]
    for record in records:
        h=record["header"]
        words=record["words"]
        if h[13]!="0" or len(words)!=int(h[11])*int(h[12])*4:
            continue
        tag=2166136261
        for word in words:
            tag=((tag^word)*16777619)&0xffffffff
        if tag!=int(h[14],16):
            continue
        valid.append(record)
    return records,valid


def key(h):
    # Same command, resource, format, mip, extent and read rectangle.
    return (h[0],h[3],h[5],h[6],*h[7:13])


def main(path):
    log,wrapped,flushes=decode(path)
    total,valid=parse(log)
    print("Wrapped",wrapped,"flushes",flushes,"readback headers",len(total),"complete validated",len(valid))
    prior=defaultdict(list)
    for record in valid:
        h=record["header"]
        if h[2]=="blur-produced":
            prior[key(h)].append(record)
        elif h[2]=="blur-source":
            before=[p for p in prior[key(h)] if int(p["header"][1])<int(h[1])]
            if before:
                source=max(before,key=lambda p:int(p["header"][1]))
                errors=sum(a!=b for a,b in zip(source["words"],record["words"],strict=True))
                print("Commit",h[0],"producer",source["header"][1],"consumer",h[1],
                      "mip",h[6],"rect",h[9:13],"changed lanes",errors)
    print("Equal sampled tiles do not establish their expected shader contents; this run adds readback synchronization.")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture",type=Path)
    main(p.parse_args().capture)

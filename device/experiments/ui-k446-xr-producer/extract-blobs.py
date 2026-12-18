#!/usr/bin/env python3
"""Verify private K446 blob records; optionally extract to a private existing artifact directory."""
import argparse
import re
from pathlib import Path
from runpy import run_path

decode=run_path(str(Path(__file__).resolve().parents[1]/"ui-k439-display/audit-k438.py"))["decode"]
HEAD=re.compile(r"K446 BLOB kind=(AIR|NIR|META|ISA|BUF) key=([0-9a-f]+) name=([\w-]+) size=(\d+) tag=([0-9a-f]{8})")
CHUNK=re.compile(r"K446 HEX (AIR|NIR|META|ISA|BUF) ([0-9a-f]+) ([\w-]+) (\d+) ([0-9a-f]+)$")

def parse(log):
    records=[]
    pending={}
    for line in log.splitlines():
        if m:=HEAD.search(line):
            key=tuple(m.groups()[:3])
            r={"key":key,"size":int(m[4]),"tag":int(m[5],16),"data":bytearray(),"invalid":False}
            records.append(r)
            pending[key]=r
        elif m:=CHUNK.search(line):
            key=tuple(m.groups()[:3])
            r=pending.get(key)
            if r is None: continue
            if int(m[4])!=len(r["data"]) or len(m[5])%2:
                r["invalid"]=True
                continue
            r["data"].extend(bytes.fromhex(m[5]))
    valid=[]
    for r in records:
        tag=2166136261
        for b in r["data"]: tag=((tag^b)*16777619)&0xffffffff
        if not r["invalid"] and len(r["data"])==r["size"] and tag==r["tag"]:
            valid.append(r)
    return records,valid

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture",type=Path)
    p.add_argument("--private-output",type=Path)
    a=p.parse_args()
    log,wrapped,flush=decode(a.capture)
    all_records,valid=parse(log)
    print("wrap",wrapped,"flushes",flush,"valid",len(valid),"of",len(all_records))
    for i,r in enumerate(valid):
        key="-".join(r["key"])
        print(key,r["size"])
        if a.private_output:
            path=a.private_output/(str(i)+"-"+key+".bin")
            with open(path,"xb",opener=lambda name,flags: __import__("os").open(name,flags,0o600)) as f: f.write(r["data"])

if __name__=="__main__": main()

#!/usr/bin/env python3
"""Decode K448 compressed test output and complete mismatch masks from private SWEETLOG."""
import argparse
from pathlib import Path
import re
from runpy import run_path
import zlib

decode=run_path(str(Path(__file__).resolve().parents[1]/"ui-k439-display/audit-k438.py"))["decode"]
HEAD=re.compile(r"K448 MAP case=(\d+) kind=(mask|pixels) raw=(\d+) compressed=(\d+) rawtag=([0-9a-f]{8}) tag=([0-9a-f]{8})$")
CHUNK=re.compile(r"K448 CHUNK case=(\d+) kind=(mask|pixels) offset=(\d+) ([0-9a-f]+)$")
def fnv(data):
    t=2166136261
    for x in data:t=((t^x)*16777619)&0xffffffff
    return t
def parse(log):
    records={}
    for line in log.splitlines():
        if m:=HEAD.search(line):
            key=(int(m[1]),m[2])
            records[key]={"raw_size":int(m[3]),"size":int(m[4]),"rawtag":int(m[5],16),"tag":int(m[6],16),"data":bytearray(),"bad":False}
        elif m:=CHUNK.search(line):
            r=records.get((int(m[1]),m[2]))
            if r is None:continue
            if int(m[3])!=len(r["data"]) or len(m[4])%2:r["bad"]=True;continue
            r["data"].extend(bytes.fromhex(m[4]))
    valid={}
    for key,r in records.items():
        limit=36864 if key[1]=="mask" else 294912
        if r["bad"] or r["raw_size"]!=limit or len(r["data"])!=r["size"] or fnv(r["data"])!=r["tag"]:continue
        try:
            obj=zlib.decompressobj()
            result=obj.decompress(r["data"],limit+1)
            if not obj.eof or obj.unused_data or obj.unconsumed_tail:continue
        except zlib.error:continue
        if len(result)==limit and fnv(result)==r["rawtag"]:valid[key]=result
    return records,valid

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument("capture",type=Path);ap.add_argument("--private-output",type=Path)
    args=ap.parse_args();log,wrap,flush=decode(args.capture);records,valid=parse(log)
    print("wrap",wrap,"valid",len(valid),"of",len(records))
    for (case,kind),data in sorted(valid.items()):
        if kind=="mask":
            bad=sum((word&15).bit_count() for word in data)
            seed=sum(bool(word&16) for word in data)
            old=sum(bool(word&32) for word in data)
            nf_pixels=sum(bool(word&64) for word in data)
            m=re.search(rf"K448 RESULT case={case} bad=(\d+) changed=(\d+) seed=(\d+) oldseed=(\d+)",log)
            if m:assert tuple(map(int,m.groups()))==(bad,len(data)-seed,seed,old)
            print(case,"bad lanes",bad,"seed",seed,"oldseed",old,"nonfinite pixels",nf_pixels)
        if args.private_output:
            with open(args.private_output/f"case-{case}-{kind}.bin","xb",opener=lambda p,f:__import__("os").open(p,f,0o600)) as file:file.write(data)
if __name__=="__main__":main()

#!/usr/bin/env python3
"""Decode retained cold-cache evidence, active payloads and matched probes privately."""
import argparse
from collections import Counter
import hashlib
import math
from pathlib import Path
import re
from runpy import run_path
import struct
import zlib

BASE=Path(__file__).resolve().parents[1]
retained=run_path(str(BASE/"ui-k439-display/read-retained.py"))["decode"]
decode=run_path(str(BASE/"ui-k439-display/audit-k438.py"))["decode"]
blobs=run_path(str(BASE/"ui-k446-xr-producer/extract-blobs.py"))["parse"]


def fnv(data):
    h=2166136261
    for b in data:h=((h^b)*16777619)&0xffffffff
    return h


def cold_status(slots,log):
    begin=re.fullmatch(r"cache build=(\S+) mode=COLD start=(\d+)",slots.get(18,""))
    end=re.fullmatch(r"cache COLD_READY mode=COLD end=(\d+) files=0/0",slots.get(21,""))
    graphics=re.fullmatch(r"graphics at=(\d+) init_end=(\d+) COLD_READY mode=COLD",slots.get(22,""))
    times=[]
    for kind in (0,1):
        m=re.fullmatch(rf"cache kind={kind} first=(\d+) hit=(\d+) miss=(\d+) mem=(\d+) air=(\d+)",slots.get(23+kind,""))
        if not m or int(m[3])<1:return False
        times.append(int(m[1]))
    if not begin or not end or not graphics:return False
    if not re.fullmatch(r"cache snapshot=snap-[0-9a-f]{32} restored=none",slots.get(20,"")):return False
    if int(graphics[2])!=int(end[1]) or not 0<int(begin[2])<=int(end[1])<=int(graphics[1])<=min(times):return False
    if "NOT_VERIFIED_COLD" in log or any("NOT_VERIFIED_COLD" in x for x in slots.values()):return False
    return True


HEAD=re.compile(r"K450 DATA c=(\d+) op=(\d+) role=([\w-]+) raw=(\d+) z=(\d+) tag=([a-f0-9]{8}) ztag=([a-f0-9]{8})$")
CHUNK=re.compile(r"K450 HEX c=(\d+) op=(\d+) role=([\w-]+) off=(\d+) ([a-f0-9]+)$")


def read_payloads(log):
    records={}
    for line in log.splitlines():
        if m:=HEAD.search(line):
            key=(int(m[1]),int(m[2]),m[3])
            if key in records:
                records[key]["bad"]=True
                continue
            records[key]={"raw":int(m[4]),"z":int(m[5]),"tag":int(m[6],16),"ztag":int(m[7],16),"bytes":bytearray(),"bad":False}
        elif m:=CHUNK.search(line):
            key=(int(m[1]),int(m[2]),m[3])
            if key not in records:continue
            r=records[key]
            if int(m[4])!=len(r["bytes"]) or len(m[5])%2 or len(r["bytes"])+len(m[5])//2>r["z"]:
                r["bad"]=True
                continue
            r["bytes"].extend(bytes.fromhex(m[5]))
    complete={}
    for key,r in records.items():
        if r["bad"] or not 0<r["raw"]<=65536*8 or r["raw"]%8 or len(r["bytes"])!=r["z"] or fnv(r["bytes"])!=r["ztag"]:continue
        try:
            obj=zlib.decompressobj()
            pixels=obj.decompress(r["bytes"],r["raw"]+1)
            if not obj.eof or obj.unused_data or obj.unconsumed_tail:continue
        except zlib.error:continue
        if len(pixels)==r["raw"] and fnv(pixels)==r["tag"]:complete[key]=pixels
    return records,complete


def halfword(value):
    return struct.unpack("<H",struct.pack("<e",value))[0]


def expected_unorm(foot,u,v,w,h,sx,sy,filter_mode):
    """Ideal normalized nearest or bilinear sample of four UNORM16 texels (row-major)."""
    px=u*w-.5;py=v*h-.5
    if math.floor(px)!=sx or math.floor(py)!=sy:return None
    if filter_mode==0:
        ix=math.floor(u*w)-sx;iy=math.floor(v*h)-sy
        if ix not in (0,1) or iy not in (0,1):return None
        return tuple(halfword(k/65535) for k in foot[iy*2+ix])
    if filter_mode==1:
        fx=px-sx;fy=py-sy
        weights=((1-fx)*(1-fy),fx*(1-fy),(1-fx)*fy,fx*fy)
        return tuple(halfword(sum(weights[i]*foot[i][k]/65535 for i in range(4))) for k in range(4))
    return None


def exact_quad(log,payloads,c,op):
    key=f"{c:x}"
    def buf(name):return payloads["BUF",key,f"op{op}-{name}"]
    try:
        state=re.search(rf"K448 STATE c={c} op={op} .*?scissor=(\d+),(\d+),(\d+),(\d+) viewport=([\d.-]+),([\d.-]+),([\d.-]+),([\d.-]+)",log)
        if not state:return None
        scissor=tuple(map(int,state.groups()[:4]))
        vp=tuple(map(float,state.groups()[4:]))
        draw=re.search(rf"K446 DRAW c={c} op={op} vs=VfxU10Xh fs=TimgA2Xhfcu_Isrc prim=3 start=0 count=6 instances=1 base_inst=0 indexed=1 index_size=2 index_off=\d+ base_vertex=0 color_writes=1",log)
        if not draw:return None
        for attr,fmt,off in ((0,24,0),(1,22,16),(2,56,32)):
            if not re.search(rf"K446 ATTR c={c} op={op} attr={attr} slot=1 format={fmt} off={off} stride=48 divisor=0",log):return None
        ind=struct.unpack("<6H",buf("indices"))
        if ind[2]!=ind[3] or ind[0]!=ind[5]:return None
        m=struct.unpack_from("<16f",buf("s0-b2"))
        t=struct.unpack_from("<4f",buf("s0-b3"))
        points=[]
        for i in (ind[0],ind[1],ind[2],ind[4]):
            pos=struct.unpack_from("<4f",buf("s0-b1"),i*48)
            uv=struct.unpack_from("<2f",buf("s0-b1"),i*48+16)
            clip=[sum(m[j*4+r]*pos[j] for j in range(4)) for r in range(4)]
            if clip[3]!=1 or clip[2]!=0:return None
            points.append((vp[0]+(1+clip[0])*vp[2]/2,vp[1]+(1-clip[1])*vp[3]/2,uv[0]*t[0]+t[2],uv[1]*t[1]+t[3]))
        a,b,c0,d=points
        if a[0]!=d[0] or b[0]!=c0[0] or a[1]!=b[1] or c0[1]!=d[1] or a[2]!=d[2] or b[2]!=c0[2] or a[3]!=b[3] or c0[3]!=d[3] or a[0]>=b[0] or a[1]>=d[1]:return None
        return a,c0,scissor,vp
    except (KeyError,struct.error):return None


def audit_probes(log):
    _,valid=blobs(log)
    payloads={tuple(r["key"]):r["data"] for r in valid}
    counts=Counter()
    for m in re.finditer(r"K450 PROBE SRC c=(\d+) op=(\d+) id=(\d+) xy=(\d+),(\d+) uv=([^,]+),([^ ]+) src=(\d+),(\d+) extent=(\d+)x(\d+) rc=0 submits=\d+/\d+",log):
        c,op,ident,x,y=map(int,m.groups()[:5])
        u,v=map(float,m.groups()[5:7]);sx,sy,w,h=map(int,m.groups()[7:11])
        quad=exact_quad(log,payloads,c,op)
        if quad is None:counts["unjoined_geometry"]+=1;continue
        a,b,scissor,vp=quad
        if not (a[0]<x+.5<b[0] and a[1]<y+.5<b[1] and scissor[0]<=x<scissor[0]+scissor[2] and scissor[1]<=y<scissor[1]+scissor[3]):
            counts["unjoined_geometry"]+=1;continue
        eu=a[2]+(x+.5-a[0])/(b[0]-a[0])*(b[2]-a[2])
        ev=a[3]+(y+.5-a[1])/(b[1]-a[1])*(b[3]-a[3])
        if not math.isclose(u,eu,rel_tol=0,abs_tol=1e-7) or not math.isclose(v,ev,rel_tol=0,abs_tol=1e-7):
            counts["coordinate_mismatch"]+=1;continue
        sampler=re.search(rf"K446 SAMP c={c} op={op} slot=0 min=(\d+) mag=(\d+) mip=2 wrap=2/2/2 norm=1 ",log)
        view=re.search(rf"K446 VIEW c={c} op={op} slot=3 bo=\d+ gen=\d+ fmt=60 mip=0-0 layer=0-0 swizzle=0/1/2/3 ",log)
        if not sampler or sampler[1]!=sampler[2] or not view:
            counts["unjoined_sampler_or_view"]+=1;continue
        foot={}
        for tap in re.finditer(rf"K450 FOOT c={c} op={op} id={ident} tap=(\d+) raw=([0-9a-f/]+)",log):
            foot[int(tap[1])]=tuple(int(s,16) for s in tap[2].split("/"))
        after=re.search(rf"K450 PROBE AFTER c={c} op={op} id={ident} xy={x},{y} covered=1 raw=([0-9a-f/]+) rc=0",log)
        if set(foot)!=set(range(4)) or not after or any(len(v)!=4 for v in foot.values()):
            counts["missing_pixels"]+=1;continue
        expected=expected_unorm([foot[i] for i in range(4)],u,v,w,h,sx,sy,int(sampler[1]))
        if expected is None:counts["ambiguous_footprint"]+=1;continue
        actual=tuple(int(x,16) for x in after[1].split("/"))
        counts["joined"]+=1
        counts["exact"]+=actual==expected
        counts["within_one_half_word"]+=len(actual)==4 and all(abs(a-b)<=1 for a,b in zip(actual,expected))
        counts["nonzero_expected_zero_actual"]+=any(expected) and not any(actual)
        print("probe",c,op,ident,"ideal",*(f"{v:04x}" for v in expected),"actual",*(f"{v:04x}" for v in actual))
    for before in re.finditer(r"K450 PROBE BEFORE c=(\d+) op=(\d+) id=(\d+) xy=(\d+),(\d+) covered=0 raw=([0-9a-f/]+) rc=0",log):
        c,op,ident,x,y=map(int,before.groups()[:5])
        quad=exact_quad(log,payloads,c,op)
        state=re.search(rf"K448 STATE c={c} op={op} clear=([0-9a-f]+) load_dc=([0-9a-f]+) store_dc=([0-9a-f]+)",log)
        if not quad or not state or any(int(v,16)&1 for v in state.groups()):
            counts["untouched_unjoined"]+=1
            continue
        a,b,scissor,_=quad
        if a[0]<=x+.5<=b[0] and a[1]<=y+.5<=b[1] and scissor[0]<=x<scissor[0]+scissor[2] and scissor[1]<=y<scissor[1]+scissor[3]:
            counts["untouched_unjoined"]+=1
            continue
        after=re.search(rf"K450 PROBE AFTER c={c} op={op} id={ident} xy={x},{y} covered=0 raw=([0-9a-f/]+) rc=0",log)
        if after:
            counts["untouched_checked"]+=1
            counts["untouched_preserved"]+=after[1]==before[6]
    print("Matched probe oracle",dict(counts),"(CPU input visibility, not proven GPU-visible input)")



def audit_isolated(log,slots):
    order=(2,16,2,16,16,2,2,16,2,16)
    prior=run_path(str(BASE/"ui-k449-provenance/audit-k449.py"))
    map_reader=run_path(str(BASE/"ui-k448-nonfinite/read-maps.py"))["parse"]
    records,valid=map_reader(log)
    print("isolated map records",len(valid),"of",len(records))
    for run,case in enumerate(order):
        slot=slots.get(8+run,"")
        record=re.fullmatch(r"run=(\d+) case=(\d+) bad=(\d+) change=(\d+) seed=(\d+) old=(\d+) nf=(\d+)",slot)
        if not record:
            print("run",run,"case",case,"no retained pixel result",slot)
            continue
        assert (int(record[1]),int(record[2]))==(run,case)
        if (run,"pixels") not in valid or (run,"mask") not in valid:
            print("run",run,"case",case,"retained only",slot)
            continue
        mask, pixels=valid[run,"mask"],valid[run,"pixels"]
        old=(0x3000,)*4
        sentinel=(0x3600,)*4 if case==16 else old
        counts=Counter()
        for i,pixel in enumerate(struct.iter_unpack("<4H",pixels)):
            want=prior["oracle"](case,i%192)
            mismatch=sum(1<<k for k in range(4) if not prior["equal"](pixel[k],want[k]))
            nf=sum((v&0x7c00)==0x7c00 for v in pixel)
            flags=mismatch|(16 if pixel==sentinel else 0)|(32 if pixel==old else 0)|(64 if nf else 0)
            assert mask[i]==flags,(run,i)
            counts["bad"]+=mismatch.bit_count()
            counts["change"]+=pixel!=sentinel
            counts["seed"]+=pixel==sentinel
            counts["old"]+=pixel==old
            counts["nf"]+=nf
        assert tuple(counts[k] for k in ("bad","change","seed","old","nf"))==tuple(map(int,record.groups()[2:]))
        print("run",run,"case",case,dict(counts))



def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture",type=Path)
    p.add_argument("--sha256",required=True)
    a=p.parse_args()
    raw=a.capture.read_bytes()
    assert hashlib.sha256(raw).hexdigest()==a.sha256
    total,flush,slots=retained(raw)
    log,wrap,seen=decode(a.capture)
    assert seen==flush and wrap==(total>4194304)
    print("SWEETLOG",total,flush,"overwrite",max(0,total-4194304))
    for i,s in slots.items():print(i,s)
    print("Native cold evidence:", "VERIFIED_COLD" if cold_status(slots,log) else "NOT_VERIFIED_COLD")
    records,payloads=read_payloads(log)
    print("valid active payloads",len(payloads),"of",len(records))
    for key,pixels in payloads.items():
        c,op,role=key
        stat=re.search(rf"K450 PIX c={c} op={op} role={role} fmt=(\d+) mip=(\d+) layer=(\d+) xy=\d+,\d+ extent=(\d+)x(\d+) full=(\d+) n=(\d+) zero=(\d+) a0=(\d+) nf=(\d+) tag=([0-9a-f]+)",log)
        if stat:
            fmt=int(stat[1]);mask=0x7fff if fmt==115 else 0xffff
            tuples=list(struct.iter_unpack("<4H",pixels))
            assert len(tuples)==int(stat[7]) and fnv(pixels)==int(stat[11],16)
            assert sum(((r|g|b)&mask)==0 for r,g,b,a in tuples)==int(stat[8])
            assert sum((a&mask)==0 for r,g,b,a in tuples)==int(stat[9])
            assert sum((v&0x7c00)==0x7c00 for pixel in tuples for v in pixel)*(fmt==115)==int(stat[10])
        print(key,len(pixels),"FNV",f"{fnv(pixels):08x}")
    if records:audit_probes(log)
    if "K450 A six independent groups" in slots.get(31,""):audit_isolated(log,slots)


if __name__=="__main__":main()

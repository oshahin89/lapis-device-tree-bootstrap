"""Pinned K450 evidence. Run with the three private files in any order."""
from collections import Counter
from hashlib import sha256
from pathlib import Path
from runpy import run_path
import math
import re
import struct
import sys
import subprocess
import tempfile

if not __debug__:
    raise RuntimeError("checks require assertions")
base = Path(__file__).resolve().parents[1]
a = run_path(str(base/'ui-k450-completion/audit-k450.py'))
reader = run_path(str(base/'ui-k439-display/audit-k438.py'))
pins = {
    'edc23fb9e1954697424295aad467274f07c7b9c07e7008275ef86a94a0df5b3c': ('Isolated',3115615,401,45),
    '66380920579901f03b9e08f717025e810a76ec0200aa57530848a368c5dceff4': ('Passive',3705544,403,80),
    'eeb1a78e07ec3a24c17a00b61513e2bf8356f6eac4618269e6d4048cb3a9cb25': ('Active',3595952,391,53),
}
cmd = 161389881


def footprints(log, blobs, op, count):
    def buf(s):
        return blobs['BUF',f'{cmd:x}',f'op{op}-{s}']
    assert f'op={op} vs=fff44700 fs=fff44900 cull=0 front_ccw=0 discard=0 scissor=0,0-64,192' in log
    for stage,addr in enumerate(('fff44700','fff44900')):
        code = blobs['ISA',addr,f'op{op}-stage{stage}']
        assert code == blobs['ISA',addr,f'op37-stage{stage}']
        print('ISA',op,stage,sha256(code).hexdigest())
    assert f'op={op} vs=VfxU10Xh fs=TimgA2Xhfcu_Isrc prim=3 start=0 count={count} instances=1 base_inst=0 indexed=1 index_size=2' in log
    assert f'op={op} slot=3 bo=64 gen=0 fmt=60 mip=0-0 layer=0-0 swizzle=0/1/2/3' in log
    assert f'op={op} slot=0 min=1 mag=1 mip=2 wrap=2/2/2 norm=1' in log
    assert f'op={op} rt=0 independent=1 enable=0 mask=f' in log
    assert f'op={op} rt=1 independent=1 enable=0 mask=0' in log
    assert re.search(rf'K448 STATE c={cmd} op={op} .*scissor=0,0,64,192 viewport=0,0,64,192',log)
    m = struct.unpack_from('<16f',buf('s0-b2'))
    t = struct.unpack_from('<4f',buf('s0-b3'))
    assert struct.unpack_from('<f',buf('s1-b2'))[0] == -16
    idx = struct.unpack(f'<{count}H',buf('indices'))
    points = {}
    for i in set(idx):
        assert i*48+40 <= len(buf('s0-b1'))
        v = struct.unpack_from('<6f',buf('s0-b1'),48*i)
        x,y,z,w = (sum(m[j*4+r]*v[j] for j in range(4)) for r in range(4))
        assert (z,w)==(0,1)
        points[i] = (32*(1+x),96*(1-y),(v[4]*t[0]+t[2])*1242,(v[5]*t[1]+t[3])*2688)
    covered = {}
    for k in range(0,count,6):
        i,j,h,r,l,s = idx[k:k+6]
        assert h==r and i==s
        p,q,b,d = [points[n] for n in (i,j,h,l)]
        for axis in (0,2):
            assert p[axis]==d[axis] and q[axis]==b[axis]
            assert p[axis+1]==q[axis+1] and d[axis+1]==b[axis+1]
        assert p[0]<b[0] and p[1]<b[1]
        for y in range(192):
            for x in range(64):
                if p[0]<=x+.5<b[0] and p[1]<=y+.5<b[1]:
                    assert (x,y) not in covered
                    covered[x,y]=tuple(p[n+2]+(v+.5-p[n])*(b[n+2]-p[n+2])/(b[n]-p[n])
                                       for n,v in enumerate((x,y)))
    # Ideal positive-weight taps, clamped to the edge. Tiny rounding near
    # texel centers can change the support. Do not infer actual GPU precision.
    taps=set()
    for u,v in covered.values():
        for x in (math.floor(u-.5),math.ceil(u-.5)):
            for y in (math.floor(v-.5),math.ceil(v-.5)):
                taps.add((max(0,min(x,1241)),max(0,min(y,2687))))
    print('op',op,'pre-depth/stencil',len(covered),'ideal tap bounds',
          [(min(c),max(c)) for c in zip(*taps)],'example',next(iter(covered.items())))
    return set(covered)


def active(log,slots,blobs):
    assert 'major=4294967295 small=37/38 ccl=39 mipn=5 glass=45' in slots[29]
    heads,data = a['read_payloads'](log)
    assert len(heads)==len(data)==18
    obs=re.findall(r'K450 OBS c=161389881 op=(\d+) role=(\S+) rc=0 submits=(\d+)/(\d+) ns=(\d+)',log)
    assert len(obs)==18 and {(cmd,int(o),r) for o,r,*_ in obs}==set(data)
    print('submission deltas',sum(int(y)-int(x) for _,_,x,y,_ in obs),'ns',sum(int(s[-1]) for s in obs))
    for (c,o,r),raw in data.items():
        assert c==cmd and not any(raw)
        n=12288 if r.startswith('small') else 83*379 if r in ('glass-before','glass-after') else 40960 >> (2*(o-39 if o<45 else int(r[-1])))
        assert len(raw)==8*n
    for op,bo,gen,mip in [(37,307,4,0),(38,307,4,0),(45,852,5,0)]+[(39+i,952,2,i) for i in range(6)]:
        assert re.search(rf'K445 BO c={cmd} op={op} role=early-rt slot=0 res=\w+ bo={bo} gen={gen} mip={mip} layer=0 plane=0',log)
    one,two = footprints(log,blobs,37,48),footprints(log,blobs,38,12)
    assert (len(one),len(two),len(one&two),len(one|two))==(4949,7980,641,12288)
    print('overlap',len(one&two),'union',len(one|two),'untouched',12288-len(one|two))
    assert 'tl: K c 161389881 d 161571385 f 1 r 0 fail 0 ops 159 subs 64 omit 0' in log
    assert 'K449 SELECT c=161389885 phase=2 sid=1 touch_seen=160661178 ops=159' in log
    for op,src,gen in [(37,64,0),(38,64,0),(39,307,4),(45,952,2)]:
        assert re.search(rf'K445 BO c={cmd} op={op} role=early-fs slot=3 res=\w+ bo={src} gen={gen} mip=0 layer=0 plane=0',log)
    assert 'K450 RT batch=3716 rt=0 bo=64 gen=0' in log
    mesa=Path("build/mesa26-linux")
    dirs=[mesa/tree/sub for tree in ("mesa-26.3.1","build") for sub in ("src","src/panfrost","include")]
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(["cc","-std=gnu11","-Wno-shift-count-overflow","-DUTIL_ARCH_LITTLE_ENDIAN=1",
                        "-DUTIL_ARCH_BIG_ENDIAN=0",*["-I"+str(d) for d in dirs],
                        str(Path(__file__).with_name("unpack.c")),"-lm","-o",tmp+"/unpack"],check=True)
        names=["fbd-1-3716"]+[f"rt-1-3716-{i}" for i in range(3)]
        subprocess.run([tmp+"/unpack"],input=b"".join(blobs["BUF",f"{cmd:x}",n] for n in names),check=True)


def check(path):
    raw=path.read_bytes()
    name,n,f,nb=pins.pop(sha256(raw).hexdigest())
    assert len(raw)==4198400 and struct.unpack_from('<8sIIQQ',raw)==(b'SWEETLOG',1,4194304,n,f)
    log=raw[4096:4096+n].decode(errors='replace')
    total,flush,slots=a['retained'](raw)
    assert (total,flush)==(n,f) and (log,False,f)==a['decode'](path)
    records,verified=a['blobs'](log)
    assert len(records)==len(verified)==nb
    print(name,n,f,nb,'UIKit',log.count('SBIconScrollView'))
    assert not a['cold_status'](slots,log) and 'error=storage budget errno=28' in log
    assert 'NOT_VERIFIED_COLD missing_marker' in log
    times=[int(re.search(r'(?:start|end|at|first)=(\d+)',slots[i])[1]) for i in (18,21,22,23,24)]
    assert times[0]<times[1]<times[2]<min(times[3:])
    offsets=[float(x) for x in re.findall(r'SBIconScrollView offset (-?[\d.]+),',log)]
    print('horizontal offsets',len(offsets),min(offsets),max(offsets),len(set(offsets)))
    print('times',times,slots[19],slots[25])
    print('wait samples',Counter(re.findall(r'K450 WAIT .*?status=(-?\d+)',log)))
    assert 'self-test: store to an unbound address: wait -2, group fatal 1' in log
    joins=list(reader['join'](log))
    print('exact swaps',len(joins),Counter(v for _,v in joins))
    panels=[int(x) for x in re.findall(r'K450 PANEL .*? raw=(\d+)',log)]
    dbv=[int(x) for x in re.findall(r'backlight: lapis: raw (\d+) .*?taken',log)]
    for label,arr in [('panel',panels),('taken',dbv)]:
        if arr: print(label,len(arr),min(arr),max(arr))
    if name=='Isolated':
        assert 'signal=40' in slots[29] and 'done=ff pass=bf' in slots[30]
        assert 'i=5 seq=1 prev=4/1 done=1 req=0' in slots[26]
        assert 'K450 GROUP END g=2 inc=10 seq=2 observed=2 fatal=0' in log
        gap=log.split('K450 OBJECT id=7 ')[1].split('K450 RUN id=8')[0]
        assert 'ends by signal 11' in gap and 'K450 SUB g=2 inc=10' not in gap
        maps=run_path(str(base/'ui-k448-nonfinite/read-maps.py'))['parse'](log)[1]
        assert set(maps)=={(r,t) for r in range(10) if r!=7 for t in ('pixels','mask')}
        assert all(len(v)==36864*(8 if t=='pixels' else 1) for (_,t),v in maps.items())
        a['audit_isolated'](log,slots)
        return
    counts=Counter()
    for line in slots.values():
        m=re.fullmatch(r'p=\d+ s=(\d+) c=(\d+) w=(\d+) o=(\d+) g=(\d+)/(\d+)/(\d+) t=(\w+)',line)
        if not m:continue
        sid,c,w,o,g,s,h,tag=m.groups()
        assert c==w and g==s
        last=re.search(rf'K448 LAST sample={c} sid={sid} writer={w} op={o} .*?res=(\w+) .*?writer_gen={g} sample_gen={s} newest_gen={h}',log)
        assert last and re.search(rf'tl: X sid {sid} c {c} .*?status 0 .*?tag {tag}',log)
        counts[sid,last[1],tag,g==h]+=1
    print('slot joins',counts)
    assert counts.total()==(9 if name=='Active' else 10)
    if name=='Active':active(log,slots,{r['key']:r['data'] for r in verified})


if __name__=='__main__':
    for path in sys.argv[1:]:check(Path(path))
    assert not pins

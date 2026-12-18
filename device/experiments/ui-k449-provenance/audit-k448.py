#!/usr/bin/env python3
"""Verify all three private hardware captures and exact failed pixel regions."""
import hashlib,re,struct,sys
from collections import Counter
from pathlib import Path
from runpy import run_path
base=Path(__file__).resolve().parents[1]
retained=run_path(str(base/'ui-k439-display/read-retained.py'))['decode']
reader=run_path(str(base/'ui-k439-display/audit-k438.py'))
map_reader=run_path(str(base/'ui-k448-nonfinite/read-maps.py'))['parse']
blobs=run_path(str(base/'ui-k446-xr-producer/extract-blobs.py'))['parse']
checks=[('2486fc4ab549ea2847a873ea4ca0a53508856fae060e7466952559656fdc1b1a',2370558,360,0),('93b4ccfacc76a6ee4676bf97c5642a666f4605a6d566cb2bddf13a69add63247',2738792,385,184),('6a49ed4166a103eb162066be96eea3c4e2a5bf5c4a75cd185907fcbc257e575c',4204213,394,1185)]
logs=[];slots=[]
for file,(digest,n,flush,home) in zip(sys.argv[1:],checks):
    p=Path(file);raw=p.read_bytes();assert len(raw)==4198400 and hashlib.sha256(raw).hexdigest()==digest
    assert struct.unpack_from('<8sIIQQ',raw)==(b'SWEETLOG',1,4194304,n,flush)
    s,wrap,f=reader['decode'](p);assert wrap==(n>4194304) and f==flush and s.count('SBIconScrollView')==home
    logs.append(s);slots.append(retained(raw)[2] if len(logs)>1 else {})
    print(p.name,n,flush,max(0,n-4194304),'XR',len(re.findall(r'tl: X sid ',s)), 'exact joins',len(list(reader['join'](s))))
assert len(logs)==3
old,s,active=logs;r=slots[1]
assert r[29]=='K448 spawn=000 wait=7ffff time=000 signal=000 init=70000 setup=000' and r[30]=='K448 done=7ffff pass=ffbd'
assert r[28]=='fail vm=2 group=2 missing=31 ring=16 susp=7 prot=7 tail=1 free=510'
assert r[27]=='groups create=19 destroy=18 retired=0 tail=8 recycled=483'
for i in range(19):assert f'K448 EXIT case={i} spawn=0 wait=1 status={768 if i>=16 else 256 if i in (1,6) else 0} timeout=0' in s
records,valid=map_reader(s);assert len(records)==len(valid)==32
for i in range(16):
    mask=valid[(i,'mask')]; bad=sum((x&15).bit_count() for x in mask);seed=sum(bool(x&16) for x in mask)
    assert bad==({1:81920,6:16384}.get(i,0)) and seed*4==bad
    if i in (1,6):
        pixels=valid[(i,'pixels')]
        for y in range(192):
            for x in range(192):
                seed=(x>=128 or y>=128) if i==1 else (x>=128 and y>=128)
                want=(0x3000,)*4 if seed else ((0x3400,0x3800,0x3a00,0x3c00) if i==1 and x>=144 else (0,0,0,0x3c00))
                assert struct.unpack_from('<4H',pixels,(y*192+x)*8)==want
                assert mask[y*192+x]==(0x3f if seed else 0)
allb,validb=blobs(s);assert len(allb)==len(validb)==32
by={tuple(v['key']):v for v in validb}
for i in (0,1,6):
    c=1262776320+i
    assert f'K446 NATIVE c={c} op={i} vs=ffff8580 fs=ffff8400 cull=0 front_ccw=0 discard=0 scissor=0,0-192,192 clear=8 resolve=c draws=4' in s
    for stage,addr,digest in [(0,'ffff8580','1461a53447fcd1ef0ee1ee58ef97e27617320fbc87be6a59ff3b50aa6ab35d8c'),(1,'ffff8400','d8a00962efbb03959cd220337b1e60c97dad412388b4437358cc8cab7fe1438f')]:
        assert hashlib.sha256(by['ISA',addr,f'op{i}-stage{stage}']['data']).hexdigest()==digest
    assert f'K446 BLEND c={c} op={i} rt=0 independent=1 enable=0 mask=f' in s
    assert f'K446 BLEND c={c} op={i} rt=1 independent=1 enable=0 mask=0' in s
assert active.count('K448 ACTIVE')==15 and active.count('K448 LAST')==92
for line in re.findall(r'K448 ACTIVE [^\n]+',active):assert 'nf_lanes=0 nf_pixels=0 nf_alpha=0' in line and 'errors=0' in line
for c in (36871658,72291995,78213215):
    for op,zero in ((0,8694),(1,8508),(2,8508)):
        assert re.search(rf'K448 ACTIVE c={c} op={op} .*?n=8694 .*?zero_rgb={zero} alpha0=0 ',active)
assert 'K448 EARLY c=86187805 sid=1 ops=178 direct=165 first=8 last=177 omitted=157 deps=8' in active
assert 'K448 EARLY c=86333156 sid=4 ops=172 direct=164 first=8 last=171 omitted=156 deps=8' in active
assert re.search(r'K448 LAST sample=199887205 sid=4 writer=93303161 op=89 .*?writer_gen=56 sample_gen=1211 newest_gen=1212',active)
assert 'tl: K c 199887205 d 199932840 f 1 r 0 fail 0 ops 17 subs 1 omit 0' in active
for which,log in zip(('K429','passive','active'),logs):
    commands=[int(v) for v in re.findall(r'backlight: lapis: raw (\d+) .*?taken',log)]
    assert len(commands)==12
    print(which,'DCS',commands,'auto_requests',log.count('sets auto to 1'),'swap_brightness',log.count("Darwin's swap brightness"))
print('PASS 32 maps, exact seed rectangles, exact VS/FS blobs, child outcomes and early writer evidence')

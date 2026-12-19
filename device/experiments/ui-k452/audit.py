"""Reproduce K451 results without saving shader bytes, logs or maps."""
from pathlib import Path
from runpy import run_path
from collections import Counter
import hashlib, re, struct, subprocess, sys, tempfile
if not __debug__: raise RuntimeError("requires assertions")
base=Path(__file__).resolve().parents[1]
a=run_path(str(base/'ui-k450-completion/audit-k450.py'))
pins={
'77be135f2cad7df4083de25028b989ae1de53fef7961ed3c02193666c20a49d5':('c',3584182,432,91),
'f2b61f997627878b66f7245dfd7e80988f376833c7b5fab1246d76059c773799':('l',2728548,397,0),
'000ab6e41262d09ca5b55e4e5fbbbd953c6bea9b4121fcc7f15895a51c875187':('i',3083880,451,50)}
def isolated(log,slots,blobs):
    a['audit_isolated'](log,slots)
    assert 'req=6345 ok=6345 noirq=0 skip=844 stale=0 waiterr=5576' in slots[25]
    assert 'signal=00' in slots[29] and 'done=ff pass=fb' in slots[30]
    maps=run_path(str(base/'ui-k448-nonfinite/read-maps.py'))['parse'](log)[1]
    assert len(maps)==20
    wrong=set()
    for i,p in enumerate(struct.iter_unpack('<4H',maps[2,'pixels'])):
        if p==(0,0,0,0x3c00):continue
        assert p==(0x3000,)*4 and maps[2,'mask'][i]==63
        wrong.add((i%192,i//192))
    spans=[(a,b,x,z) for a,b in [(0,6),(8,10),(128,160),(161,163)] for x,z in [(128,192)]]
    spans.extend((a,b,128,160) for a,b in [(6,8),(10,15),(16,17),(18,20),(163,164)])
    spans.extend([(15,16,136,144),(15,16,152,160),(160,161,136,192)])
    assert wrong=={(x,y) for a,b,u,v in spans for y in range(a,b) for x in range(u,v)}
    assert len(wrong)==3112 and all((x^j,y) in wrong for x,y in wrong for j in range(8))
    tiles=Counter((x//32,y//32) for x,y in wrong)
    print('32x32 occupancy',sorted(tiles.items()))
    print('rows per half-open x span',Counter(tuple(x for x in range(193) if ((x,y) in wrong)!=((x-1,y) in wrong)) for y in range(192)))
    assert log.index('K451 STEP run=2 step=15')<log.index('K448 BAD case=2 xy=128,0')<log.index('K450 DONE g=2 inc=6 seq=2')
    inputs=bytearray()
    for r in range(10):
        batch=2 if r in (7,9) else 1
        key=f'{0x4b447000+r:x}'
        for stage,addr in enumerate(('ffff8d00','ffff8b80') if batch==2 else ('ffff8580','ffff8400')):
            code=blobs['ISA',addr,f'op{r}-stage{stage}']
            assert code==blobs['ISA',('ffff8580','ffff8400')[stage],f'op0-stage{stage}']
            if r==2:print('ISA',stage,hashlib.sha256(code).hexdigest())
        for n in ('fbd-{}-{}','rt-{}-{}-0','rt-{}-{}-1'):
            data=blobs['BUF',key,n.format(batch,batch)]
            if r in (2,5,6,8):assert data==blobs['BUF','4b447000',n.format(1,1)]
            inputs.extend(data)
    mesa=Path('build/mesa26-linux')
    dirs=[mesa/tree/sub for tree in ('mesa-26.3.1','build') for sub in ('src','src/panfrost','include')]
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(['cc','-std=gnu11','-Wno-shift-count-overflow','-DUTIL_ARCH_LITTLE_ENDIAN=1','-DUTIL_ARCH_BIG_ENDIAN=0',
          *['-I'+str(d) for d in dirs],str(Path(__file__).with_name('unpack.c')),'-lm','-o',tmp+'/unpack'],check=True)
        subprocess.run([tmp+'/unpack'],input=inputs,check=True)
for filename in sys.argv[1:]:
    path=Path(filename)
    raw=path.read_bytes()
    name,n,f,nb=pins.pop(hashlib.sha256(raw).hexdigest())
    assert len(raw)==4198400 and struct.unpack_from('<8sIIQQ',raw)==(b'SWEETLOG',1,4194304,n,f)
    log=raw[4096:4096+n].decode(errors='replace')
    total,flush,slots=a['retained'](raw)
    assert (total,flush)==(n,f) and (log,False,f)==a['decode'](path)
    records,verified=a['blobs'](log)
    assert len(records)==len(verified)==nb
    assert 'build=K451-'+name in slots[18] and 'flags=8' in slots[21]
    times=[int(re.search(r'(?:start|end|at|first)=(\d+)',slots[i])[1]) for i in (18,21,22,23,24)]
    assert times[0]<times[1]<times[2]<min(times[3:])
    assert 'NOT_VERIFIED_COLD missing_marker stage=open errno=2' in log
    hits=[re.search(rf'CACHE counts pid=40 kind={k} first=\d+ hit=(\d+) miss=(\d+)',log).groups() for k in range(2)]
    assert hits==([('1','0')]*2 if name=='i' else [('0','1')]*2)
    joins=run_path(str(base/'ui-k439-display/audit-k438.py'))['join']
    samples=Counter(v for _,v in joins(log))
    assert sum(samples.values())=={'c':33,'l':58,'i':52}[name]
    assert log.count('SBIconScrollView')=={'c':4,'l':0,'i':137}[name]
    print('top sampled joins',samples.most_common(2))
    print(name,n,f,nb,times,hits,slots[25])
    print('sampled wait status',Counter(re.findall(r'K450 WAIT .*?status=(-?\d+)',log)))
    if name=='i':isolated(log,slots,{r['key']:r['data'] for r in verified})
    else:
        plans=re.findall(r'K449 PLAN [^\n]+',log)
        print('plan/exec/ccl',len(plans),log.count('K449 EXEC'),sum('IsrcCcl' in p for p in plans))
        if name=='l':
            assert len(plans)==log.count('K449 EXEC')==248
            assert not any('IsrcCcl' in p for p in plans)
            assert 'K449 PLAN c=82765161 op=75' in log
assert not pins

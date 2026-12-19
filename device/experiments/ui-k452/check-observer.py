"""O-only audit. Verify first, GPU copy, later CPU read and observer prerequisites separately."""
from pathlib import Path
from runpy import run_path
import struct,sys,re,zlib
from collections import Counter
if not __debug__:raise RuntimeError("checks require assertions")
base=Path(__file__).resolve().parents[1]
reader=run_path(str(base/'ui-k448-nonfinite/read-maps.py'))
def maps(log,kind):
    # Reuse the bounded K448 decoder, excluding other record kinds before relabelling.
    lines=[s.replace('kind='+kind+' ','kind=pixels ') for s in log.splitlines() if 'kind='+kind+' ' in s]
    return {n:v for (n,k),v in reader['parse']('\n'.join(lines))[1].items()}
def analyze(log):
    raw=[maps(log,k) for k in ('pixels','sample','reread')]
    for r in range(10):
        chunk=log.split(f'K450 RUN id={r} ',1)[-1].split('K450 RUN id=',1)[0]
        rows=re.findall(rf'K452 OBS run={r} kind=(\w+) bad=(\d+) vs_first=(\d+) upload=(\d+) sentinel=(\d+) wait=(\d) tag=(\w+)',chunk)
        if [a[0] for a in rows]!=['sample','calibration','reread','load','clear','constant'] or not all(r in v for v in raw):
            print(r,'INCOMPLETE');continue
        first,copy,later=(v[r] for v in raw)
        assert all(f'{reader["fnv"](b):08x}'==rows[j][-1] for j,b in [(0,copy),(2,later)])
        calibrated=rows[1][1]=='0' and rows[1][-1]==cal_tag
        back=re.findall(rf'K452 BACKING run={r} .*? n=(\d+) diff=(\d+) rc=(-?\d+)',chunk)
        print(r,'copy calibration',calibrated,'backing',back,'control bad lanes',[a[1] for a in rows[3:]])
        if not calibrated:continue
        triples=Counter()
        for i,(x,y,z) in enumerate(zip(*[struct.iter_unpack('<4H',v) for v in (first,copy,later)])):
            # Only classify the uniform experiment here. Case 16 uses the full K450 audit.
            if r in (0,2,5,6,8):
                def label(p):
                    if p==(0,0,0,0x3c00):return 'expected'
                    return {(0x3000,)*4:'upload',(0x3600,)*4:'clear',(0x3900,)*4:'copy-seed'}.get(p,'other')
                triples[label(x),label(y),label(z)]+=1
            else:triples[x==y,y==z,x==z]+=1
        print(r,triples)
cal=bytearray()
for y in range(192):
    for x in range(192):
        for channel in range(4):
            value=1024*13 + ((148*x+785*y+37*channel)%1024)
            cal.extend(struct.pack('<H',value))
cal_tag=f'{reader["fnv"](cal):08x}'
def check_geometry(stage):
    header=(stage/'replay_data.h').read_text().split('replay_indices[] = {')[1].split('};')[0]
    indices=struct.unpack('<24H',bytes(int(x,16) for x in re.findall('0x(..)',header)))
    verts=[(48*(q+dx),192*dy) for q in range(4) for dx,dy in ((0,0),(1,0),(1,1),(0,1))]
    seen=Counter()
    for t in range(0,24,3):
        tri=[verts[i] for i in indices[t:t+3]]
        for y in range(192):
            for x in range(min(a for a,b in tri),max(a for a,b in tri)):
                for (a,b),(c,d) in zip(tri,tri[1:]+tri[:1]):
                    side=(c-a)*(2*y+1-2*b)-(d-b)*(2*x+1-2*a)
                    if side<0 or (side==0 and not (d<b or (d==b and c>a))):break
                else:seen[x,y]+=1
    assert len(seen)==36864 and set(seen.values())=={1}
    assert all(0x3400+((37*i+17*(i//768))&1023)==w[0] for i,w in enumerate(struct.iter_unpack('<H',cal)))
    assert all(0x3400<=w[0]<0x3800 for w in struct.iter_unpack('<H',cal))
    print('PASS 36,864 single pixel-center hits, 147,456 calibration lanes',cal_tag)
    compressed=zlib.compress(cal)
    lines=[f'K448 MAP case=2 kind=sample raw={len(cal)} compressed={len(compressed)} rawtag={cal_tag} tag={reader["fnv"](compressed):08x}']
    lines+=['K448 CHUNK case=2 kind=sample offset=0 '+compressed.hex()]
    assert maps('\n'.join(lines),'sample')=={2:cal}
    assert not maps('\n'.join(lines)[:-2],'sample')
if __name__=='__main__':
    check_geometry(Path(sys.argv[1]))
    if len(sys.argv)>2:analyze(reader['decode'](Path(sys.argv[2]))[0])

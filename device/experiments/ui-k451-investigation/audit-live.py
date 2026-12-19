"""Report ideal CPU footprints and independent observation evidence. No frame verdict."""
import sys,struct,re,math
from pathlib import Path
from runpy import run_path
prior=run_path(str(Path(__file__).resolve().parents[1]/'ui-k450-completion/audit-k450.py'))
def predict(window,u,v,w,h,sx,sy):
    # One linear normalized clamp-to-edge sample, RGBA16 UNORM, no blending.
    fx=min(w-1,max(0,u*w-.5))-sx
    fy=min(h-1,max(0,v*h-.5))-sy
    if not (0<=fx<=1 and 0<=fy<=1):raise ValueError('outside captured footprint')
    weights=((1-fx)*(1-fy),fx*(1-fy),(1-fx)*fy,fx*fy)
    return tuple(prior['halfword'](sum(a*b for a,b in zip(ch,weights))/65535) for ch in zip(*window))

def audit(log):
    n=0
    for m in re.finditer(r'K450 PROBE SRC c=(\d+) op=(\d+) id=(\d+) xy=(\d+,\d+) uv=([^,]+),([^ ]+) src=(\d+),(\d+) extent=(\d+)x(\d+) rc=0 ',log):
        c,o,i,xy,u,v,x,y,w,h=m.groups()
        key=f'c={c} op={o}'
        if not re.search(rf'K451 SMALL {key} probes=',log):continue
        for pattern in [rf'K446 SAMP {key} slot=0 min=1 mag=1 mip=2 wrap=2/2/2 norm=1 ',
                        rf'K446 VIEW {key} slot=3 bo=\d+ gen=\d+ fmt=60 mip=0-0 layer=0-0 swizzle=0/1/2/3 ',
                        rf'K446 .*?{key} rt=0 independent=1 enable=0 mask=f']:
            if not re.search(pattern,log):raise ValueError('missing pipeline evidence '+pattern)
        taps=re.findall(rf'K450 FOOT {key} id={i} tap=(\d) raw=([a-f0-9/]+)',log)
        if [t for t,_ in taps]!=list('0123'):raise ValueError('missing/duplicate taps')
        window=[[int(s,16) for s in raw.split('/')] for _,raw in taps]
        if any(len(a)!=4 or max(a)>65535 for a in window):raise ValueError('bad texel')
        exp=predict(window,float(u),float(v),int(w),int(h),int(x),int(y))
        print(key,xy,'ideal', '/'.join('%04x'%a for a in exp),'alpha bounds UNORM16',min(t[3] for t in window),max(t[3] for t in window))
        for pattern in [rf'K450 PROBE (?:BEFORE|AFTER) {key} id={i} xy={xy} .*',rf'K451 DIRECT {key} id={i} .*',rf'K451 SAMPLES {key} .*']:
            print(re.findall(pattern,log) or 'missing')
        n+=1
    if not n:raise ValueError('no matched small probes')
if __name__=='__main__':
    if len(sys.argv)==1:
        t=[[0,0,0,k] for k in (0,65535,0,65535)]
        assert predict(t,.5,.5,2,2,0,0)==(0,0,0,0x3800)
        assert predict(t,1,.5,2,2,0,0)[3]==0x3c00
        assert predict(t,0,.5,2,2,0,0)[3]==0
        print('PASS center and both clamped edges')
    else:audit(prior['decode'](Path(sys.argv[1]))[0])

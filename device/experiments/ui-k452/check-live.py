"""Conservative RT0 witness. Reject ambiguous, stale, tiled and incomplete captures."""
import re, sys
from pathlib import Path
from runpy import run_path
a=run_path(str(Path(__file__).resolve().parents[1]/'ui-k450-completion/audit-k450.py'))
def witness(log,c,op):
    key=f'{c:x}'
    def unique(pattern,text):
        matches=re.findall(pattern,text)
        if len(matches)!=1:raise ValueError(f'{len(matches)} matches for {pattern[:32]}')
        return matches[0]
    res,bo,g,m,l,pitch,base,offset=unique(
        rf'K445 BO c={c} op={op} role=early-rt slot=0 res=(\w+) bo=(\d+) gen=(\d+) mip=(\d+) layer=(\d+) plane=0 fmt=56 pitch=(\d+) mod=0 base=(\w+) off=(\d+) ',log)
    if l!='0':raise ValueError('layer stride needs independent reconstruction')
    extent=unique(rf'K450 PIX c={c} op={op} role=(?:small-after-first|small-after-last|ccl-output|blur-mip|alt-base|alt-mip) fmt=115 mip={m} layer={l} xy=0,0 extent=(\d+x\d+) full=1 ',log)
    start=unique(rf'K450 FBD key={key} op={op} batch=\d+ addr=\w+ size={extent} tile=\d+ packed_tile=\d+ rts=\d+',log)
    batch=re.search(r'batch=(\d+)',start)[1]
    tail=log.split(start,1)[1].split('K450 FBD key=',1)[0]
    unique(rf'K450 RT batch={batch} rt=0 bo={bo} gen={g} va={base} map=\S+ mod=0 mip={m} layer={l}\b',tail)
    addr=int(base,16)+int(offset)
    wb=unique(rf'K450 WB batch={batch} rt=0 clear=\d preload=\d discard=\d enable=\d base={addr:x} stride={pitch} ',tail)
    unique(rf'K450 CS key={key} op={op} batch={batch} .*?result=0\b',tail)
    _,valid=a['blobs'](log)
    names=[r['key'][2] for r in valid if r['key'][:2]==('BUF',key)]
    n=unique(rf'(?m)^fbd-(\d+)-{batch}$','\n'.join(names))
    if names.count(f'rt-{n}-{batch}-0')!=1:raise ValueError('RT payload missing or duplicated')
    return res,bo,g,wb
if __name__=='__main__':
    log,wrap,_=a['decode'](Path(sys.argv[1]))
    print('wrapped',wrap,'events',[(k,log.count('K452 '+k)) for k in ('armed','scan','SELECT','BEGIN','END')])
    for c,op in sorted(set(re.findall(r'K450 PIX c=(\d+) op=(\d+) role=\S+ fmt=115 ',log))):
        try:print(c,op,'candidate only',witness(log,int(c),int(op)))
        except ValueError as e:print(c,op,'unmatched',e)

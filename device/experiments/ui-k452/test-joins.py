from runpy import run_path
from pathlib import Path
import sys
j=run_path(str(Path(__file__).with_name('check-live.py')))
def reject(log,c,op):
    try:j['witness'](log,c,op)
    except ValueError:return
    raise AssertionError('unrelated batch accepted')
old=j['a']['decode'](Path(sys.argv[1]))[0]
reject(old,161389881,37)
# Synthetic role and extent on an actual checksum-valid isolated descriptor.
log=j['a']['decode'](Path(sys.argv[2]))[0]
log=log.replace('role=k450-read slot=0 res=0x1020c9800','role=early-rt slot=0 res=0x1020c9800')
log+='\nK450 PIX c=1262776322 op=2 role=alt-base fmt=115 mip=0 layer=0 xy=0,0 extent=192x192 full=1 n=36864\n'
assert j['witness'](log,1262776322,2)[1]=='14'
for a,b in [('bo=14 gen=1 va=','bo=14 gen=2 va='),('extent=192x192','extent=192x191'),('stride=1536','stride=1544'),('name=fbd-1-1','name=previous')]:
    reject(log.replace(a,b),1262776322,2)
print('PASS original XR rejection, synthetic positive, generation/size/pitch/payload rejection')

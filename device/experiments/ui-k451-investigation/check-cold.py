"""Fail closed for missing, ambiguous or out-of-order K451 compilation evidence."""
from pathlib import Path
from runpy import run_path
import re
import sys

audit=run_path(str(Path(__file__).resolve().parents[1]/'ui-k450-completion/audit-k450.py'))


def verified(slots,log):
    if not audit['cold_status'](slots,log):
        return False
    if not re.fullmatch(r'cache prev=\d+/\d+ bytes=\d+/\d+',slots.get(19,'')):
        return False
    start=int(slots[18].split('start=')[1])
    end=int(slots[21].split('end=')[1].split()[0])
    graphics=int(slots[22].split('at=')[1].split()[0])
    events=re.findall(r'K450 CACHE graphics pid=(\d+) at=(\d+) COLD_READY mode=COLD start=(\d+) end=(\d+)',log)
    if len(events)!=log.count('K450 CACHE graphics pid=') or any(
            (int(s),int(e))!=(start,end) or int(at)<=end for _,at,s,e in events):
        return False
    owners=[p for p,at,_,_ in events if int(at)==graphics]
    if len(owners)!=1:
        return False
    owner=owners[0]
    lookups=re.findall(r'K450 CACHE first_lookup pid=(\d+) kind=([01]) at=(\d+)',log)
    if len(lookups)!=log.count('K450 CACHE first_lookup pid='):
        return False
    for p,k,t in lookups:
        if not any(pid==p and int(at)<=int(t) for pid,at,_,_ in events):
            return False
    for kind in ('0','1'):
        seen=[(int(t),p) for p,k,t in lookups if k==kind]
        retained=int(slots[23+int(kind)].split('first=')[1].split()[0])
        if not seen or min(seen)!=(retained,owner):
            return False
        if not re.search(rf'K450 CACHE counts pid={owner} kind={kind} first={retained} hit=0 miss=1 ',log):
            return False
        compiled=re.findall(rf'K451 COMPILED pid={owner} kind={kind} at=(\d+)',log)
        if len(compiled)!=1 or int(compiled[0])<retained:
            return False
    return True


if __name__=='__main__':
    path=Path(sys.argv[1])
    _,_,slots=audit['retained'](path.read_bytes())
    log,wrap,_=audit['decode'](path)
    ok=not wrap and verified(slots,log)
    print('VERIFIED_COLD' if ok else 'NOT_VERIFIED_COLD')
    sys.exit(0 if ok else 1)

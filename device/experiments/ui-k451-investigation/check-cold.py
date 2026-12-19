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


def receipt(slots,log):
    """Separate boot witness when the sandbox denies opening the marker."""
    begin=re.fullmatch(r'cache build=K451-\w+ mode=COLD start=(\d+)',slots.get(18,''))
    end=re.fullmatch(r'cache COLD_READY mode=COLD end=(\d+) files=0/0',slots.get(21,''))
    if not begin or not end or not 0<int(begin[1])<=int(end[1]):return False
    if not re.fullmatch(r'cache prev=\d+/\d+ bytes=\d+/\d+',slots.get(19,'')):return False
    if not re.fullmatch(r'cache snapshot=snap-[0-9a-f]{32} restored=none',slots.get(20,'')):return False
    expected=f'K451 RECEIPT state=COLD_READY mode=COLD start={begin[1]} end={end[1]} rc=0'
    if log.count('K451 RECEIPT')!=1 or expected+'\n' not in log or 'CACHE error=' in log:return False
    events=re.findall(r'K451 START pid=(\d+) at=(\d+) bb=([01])',log)
    if len(events)!=log.count('K451 START') or len(events)!=log.count('K450 CACHE graphics pid='):return False
    if any(int(t)<=int(end[1]) for _,t,_ in events):return False
    bb=[(pid,t) for pid,t,b in events if b=='1']
    if len(bb)!=1:return False
    owner,at=bb[0]
    if slots.get(22)!=f'graphics at={at} init_end=0 NOT_VERIFIED_COLD mode=unknown':return False
    if any('NOT_VERIFIED_COLD' in v for k,v in slots.items() if k!=22):return False
    for pid,t,_ in events:
        marker=rf'K450 CACHE graphics pid={pid} at={t} (?:NOT_VERIFIED_COLD missing_marker stage=open errno=(?:1|13)|COLD_READY mode=COLD start={begin[1]} end={end[1]})\n'
        if not re.search(marker,log):return False
    lookup=re.findall(r'K450 CACHE first_lookup pid=(\d+) kind=([01]) at=(\d+)',log)
    if len(lookup)!=log.count('K450 CACHE first_lookup'):return False
    if any(not any(p==pid and int(t)<=int(when) for p,t,_ in events) for pid,_,when in lookup):return False
    for kind in (0,1):
        retained=re.fullmatch(rf'cache kind={kind} first=(\d+) hit=\d+ miss=[1-9]\d* mem=\d+ air=\d+',slots.get(23+kind,''))
        hits=[(int(t),pid) for pid,k,t in lookup if k==str(kind)]
        if not retained or not hits or min(hits)!=(int(retained[1]),owner):return False
        if f'K450 CACHE counts pid={owner} kind={kind} first={retained[1]} hit=0 miss=1 ' not in log:return False
        done=re.findall(rf'K451 COMPILED pid={owner} kind={kind} at=(\d+)',log)
        if len(done)!=1 or int(done[0])<int(retained[1]):return False
    return True


if __name__=='__main__':
    path=Path(sys.argv[1])
    _,_,slots=audit['retained'](path.read_bytes())
    log,wrap,_=audit['decode'](path)
    ok=not wrap and verified(slots,log)
    if not ok and not wrap and receipt(slots,log):
        print('VERIFIED_COLD_BY_RECEIPT marker inaccessible')
        sys.exit(0)
    print('VERIFIED_COLD' if ok else 'NOT_VERIFIED_COLD')
    sys.exit(0 if ok else 1)

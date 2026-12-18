#!/usr/bin/env python3
"""Summarize time-bracketed UIKit activity and direct XR/presentation witnesses.

A temporal neighbor is not a causal command join. SID and swap joins are
separate, and pixels are sampled fingerprints, not physical scanout.
"""
from collections import defaultdict
from pathlib import Path
import re
import runpy
import sys

base = Path(__file__).resolve().parents[1]
reader = runpy.run_path(str(base / 'ui-k439-display/audit-k438.py'))
ENTER = re.compile(r'tl: UIKit sendEvent enter (\d+) at (\d+) .*?touches (\d+) .*?main ([01])')
EXIT = re.compile(r'tl: UIKit sendEvent exit (\d+) at (\d+)')
OFFSET = re.compile(r'tl: UIKit gesture (\d+) home-(before|after).*?view SBIconScrollView offset ([-\d.]+),([-\d.]+)')
COMMAND = re.compile(r'tl: K c (\d+) d (\d+) f (\d+) r (-?\d+) fail (\d+) ops (\d+) subs (\d+) omit (\d+)')
XR = re.compile(r'tl: X sid (\d+) c (\d+) d (\d+) at (\d+) end (\d+) pitch \d+ status 0 seed \d+/\d+ tag (\w+)')
LEDGER = re.compile(r'K448 LAST sample=(\d+) sid=(\d+) writer=(\d+) op=(\d+).*?writer_gen=(\d+) sample_gen=(\d+) newest_gen=(\d+)')


def audit(log):
    exits = {int(i): int(t) for i, t in EXIT.findall(log)}
    offsets = defaultdict(dict)
    for i, phase, x, y in OFFSET.findall(log):
        offsets[int(i)][phase] = (float(x), float(y))
    events = [(int(i), int(t), exits[int(i)]) for i, t, n, main in ENTER.findall(log)
              if main == '1' and int(n) > 0 and int(i) in exits and int(t) <= exits[int(i)]]
    commands = [(int(c), int(d), int(f), int(r), int(fail)) for c, d, f, r, fail, *_ in COMMAND.findall(log)]
    surfaces = [(int(s), int(c), int(end), tag) for s, c, _, _, end, tag in XR.findall(log)]
    presents = [(int(record[2]), int(value[0]), value[1:4], int(value[4]))
                for record, value in reader['join'](log)]
    ledger = {(int(sample), int(sid)): (int(writer), int(op), int(wgen), int(sgen), int(newgen))
              for sample,sid,writer,op,wgen,sgen,newgen in LEDGER.findall(log)}
    print('paired main-thread touch events', len(events), 'paired scroll offsets',
          sum('before' in v and 'after' in v for v in offsets.values()), 'XR observations', len(surfaces),
          'exact swap/source/panel joins', len(presents), 'K448 writer observations', len(ledger))
    # Summarize distinct 10-second activity intervals instead of dumping all touch coordinates.
    by_window = defaultdict(list)
    for event in events:
        by_window[event[1] // 10000000].append(event)
    for bucket, group in sorted(by_window.items()):
        start, stop = bucket * 10000000, (bucket + 1) * 10000000
        movement = sum('before' in offsets[i] and 'after' in offsets[i] and offsets[i]['before'] != offsets[i]['after']
                       for i, _, _ in group)
        done = [c for c in commands if start <= c[1] < stop and c[2] == 1 and c[3] == c[4] == 0]
        xr = [(s,c,t,tag) for s,c,t,tag in surfaces if start <= t < stop]
        pres = [p for p in presents if start <= p[0] < stop]
        distinct = defaultdict(set)
        for s,c,t,tag in xr:
            distinct[s].add(tag)
        print(f'{start/1e6:.0f}-{stop/1e6:.0f}s touches={len(group)} scroll_changes={movement} '
              f'completed={len(done)} xr={len(xr)} per_sid_tags={dict((s,len(tags)) for s,tags in distinct.items())} '
              f'present={len(pres)} late={sum(p[3] for p in pres)}')
        for s,c,t,tag in xr:
            if (c,s) in ledger:
                w,op,wg,sg,ng = ledger[(c,s)]
                print(f'  sid={s} sample={c} candidate={w}/{op} generation={wg}/{sg}/{ng}')


if __name__ == '__main__':
    log, wrap, flushes = reader['decode'](Path(sys.argv[1]))
    print('wrapped', wrap, 'flushes', flushes)
    audit(log)

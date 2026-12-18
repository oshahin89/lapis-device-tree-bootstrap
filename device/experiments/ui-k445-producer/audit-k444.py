#!/usr/bin/env python3
"""Audit both private K444 captures without exporting any raw records."""
import argparse
import hashlib
import re
from pathlib import Path
from runpy import run_path

root = Path(__file__).resolve().parents[1]
retained = run_path(str(root / 'ui-k439-display/read-retained.py'))['decode']
rb = run_path(str(root / 'ui-k444-spatial/audit-readback.py'))


def audit(path, active):
    raw = path.read_bytes()
    expected = ('d0d29a4418b48b8ef5ff7da5f96ae2e43163dd4d0b0a88615a0cba7d11e2293e'
                if active else '01df10f4a337bac1f2b9c484adb800de3908aa8ee2415edee458a7699fade052')
    assert len(raw) == 4198400 and hashlib.sha256(raw).hexdigest() == expected
    total, flushes, entries = retained(raw)
    assert (total, flushes) == ((4363842, 448) if active else (4053631, 485))
    log, wrap, decoded_flushes = rb['decode'](path)
    assert bool(wrap) == active and decoded_flushes == flushes
    for slot in [*range(8, 25), 31]:
        assert re.fullmatch(r'mode=--[\w-]+ spawn=0 wait=1 status=0 timeout=0 sec=\d+', entries[slot])
    assert entries[29] == 'rebase mask=3f view-contract=1'
    assert entries[30] == 'chain outcomes done=ff pass=ff'
    assert entries[27] == f'groups create=21 destroy=20 retired=0 tail={70 if active else 72} recycled=543'
    assert 28 not in entries
    for mode in (0, 1):
        assert f'K444 FULL RANGE edge={mode} mask=3f' in log
    count = log.count('SBIconScrollView')
    assert count == (629 if active else 521)
    print('READBACK' if active else 'SPATIAL', 'payload', total, 'flushes', flushes,
          'overwritten', max(0, total-4194304), '18 children OK, scroll records', count)
    if not active:
        return
    all_records, valid = rb['parse'](log)
    assert len(all_records) == len(valid) == 17
    assert sum(len(v['words']) for v in valid) == 8816
    assert not any(word for v in valid for word in v['words'])
    c = 127030073
    resource = valid[0]['header'][3]
    assert all(v['header'][0] == str(c) and v['header'][3] == resource for v in valid)
    full_mips = {int(h[6]) for v in valid if (h := v['header'])[7:9] == h[11:13]}
    assert full_mips == {4, 5}
    for lod in range(5):
        assert f'K444 RB SELECT c={c} op={16+lod} lod={lod} dest={lod+1}' in log
    assert f'content op c {c} op 15 kind 3 clear 01 dontcare_load 02 dontcare_store 02 fbfetch 00' in log
    assert f'content rt c {c} batch 8 index 0 resource {resource} level 0' in log
    assert f'content submit c {c} op 16 batch 8 group 1 seq 783 result 0' in log
    assert f'content fence c {c} op 16 group 1 seq 783 result 0' in log
    for op in (5, 6):
        assert re.search(rf'K442 VIEW c={c} op={op} slot=3 .* bo=176 gen=5', log)
    for op in (21, 22):
        assert re.search(rf'K442 VIEW c={c} op={op} slot=3 .* bo=345 gen=2', log)
    assert not any('glass' in v['header'][2] for v in valid)
    touch = sorted(int(t) for t in re.findall(r'tl: UIKit sendEvent enter \d+ at (\d+)', log))
    print('17/17 validated regions, 8816 zero words, full mips 4 and 5')
    print('mip-0 producer candidate op15 batch8 sequence783, timing bracket',
          max(t for t in touch if t < c), min(t for t in touch if t > c))
    print('BO176 generation5 dependency and expected content unresolved; no glass payload')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('spatial', type=Path)
    p.add_argument('readback', type=Path)
    args = p.parse_args()
    audit(args.spatial, False)
    audit(args.readback, True)

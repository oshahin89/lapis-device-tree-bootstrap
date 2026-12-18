#!/usr/bin/env python3
"""Verify the retained K449 Late capture before the remaining comparisons."""
from collections import Counter
import hashlib
from pathlib import Path
import re
from runpy import run_path
import struct
import sys

base = Path(__file__).resolve().parents[1]
path = Path(sys.argv[1])
raw = path.read_bytes()
assert len(raw) == 4198400
assert hashlib.sha256(raw).hexdigest() == '7040633a83898768f2724b949814a28d3dbbb8dbfb9da7a38349225887e33c1a'
assert struct.unpack_from('<8sIIQQ', raw) == (b'SWEETLOG',1,4194304,4655538,405)
_, _, slots = run_path(str(base/'ui-k439-display/read-retained.py'))['decode'](raw)
reader = run_path(str(base/'ui-k439-display/audit-k438.py'))
log, wrapped, flushes = reader['decode'](path)
assert wrapped and flushes == 405
plan = Counter(re.findall(r'K449 PLAN c=(\d+) op=(\d+)',log))
execute = Counter(re.findall(r'K449 EXEC c=(\d+) op=(\d+)',log))
assert plan == execute and len(plan) == 723 and set(plan.values()) == {1}
counts = Counter(c for c, _ in plan)
assert sorted(counts.values()) == [119,129,131,146,198]
assert [int(p) for p in re.findall(r'K449 SELECT c=\d+ phase=(\d+)',log)] == list(range(5))
for i, gens in enumerate(zip([14,149,514,817,1206],[17,128,390,841,1149])):
    for j, generation in enumerate(gens):
        record=slots[8+i*2+j]
        m=re.fullmatch(r'p=(\d+) s=(\d+) c=(\d+) w=(\d+) o=\d+ g=(\d+)/(\d+)/(\d+) t=(\w+)',record)
        assert m and m[1]==str(i) and m[2]==str(1 if j==0 else 4) and m[3]==m[4]
        assert m[5]==m[6]==m[7]==str(generation) and m[8]==('f2f9601c' if j==0 else '8805b8d6')
        print(record)
joined=list(reader['join'](log))
assert len(joined)==60
print('Exact swap/source/mapped joins:',Counter(v for _,v in joined))
bl = [dict(re.findall(r'(\w+)=(-?\d+)',line)) for line in re.findall(r'K449 BL at=[^\n]+',log)]
assert len(bl)==149 and all(r['auto']=='1' and r['user']=='1000' for r in bl)
raw_values=list(map(int,re.findall(r'backlight: lapis: raw (\d+) .*?taken',log)))
assert len(raw_values)==156 and (min(raw_values),max(raw_values))==(3800,4084)
for k in ['at','lux','offset','power','cap','want','target','goal','level','mapped','shown','raw','pending']:
    vals=[int(r[k]) for r in bl if k in r]
    print(k,min(vals),max(vals))
print('PASS full capture, 723 accepted operation records, 10 retained surface records and brightness range')

from pathlib import Path
from runpy import run_path

check=run_path(str(Path(__file__).with_name('check-cold.py')))['verified']
slots={18:'cache build=K451 mode=COLD start=10',
       19:'cache prev=10/0 bytes=455/0',
       20:'cache snapshot=snap-'+'a'*32+' restored=none',
       21:'cache COLD_READY mode=COLD end=20 files=0/0',
       22:'graphics at=30 init_end=20 COLD_READY mode=COLD',
       23:'cache kind=0 first=40 hit=2 miss=3 mem=1 air=3',
       24:'cache kind=1 first=50 hit=0 miss=4 mem=0 air=3'}
log='K450 CACHE graphics pid=39 at=30 COLD_READY mode=COLD start=10 end=20\n'
for k,t in enumerate((40,50)):
    log+=f'K450 CACHE first_lookup pid=39 kind={k} at={t}\n'
    log+=f'K450 CACHE counts pid=39 kind={k} first={t} hit=0 miss=1 mem=0 air=1\n'
    log+=f'K451 COMPILED pid=39 kind={k} at={t+3}\n'
assert check(slots,log)
for original,replacement in [('hit=0','hit=1'),('at=43','at=39'),('at=30','at=20'),
                             ('COMPILED','omitted'),('end=20','end=10')]:
    assert not check(slots,log.replace(original,replacement))
assert not check(slots,log+'K450 CACHE first_lookup pid=72 kind=0 at=15\n')
assert not check(slots,log+'NOT_VERIFIED_COLD')
print('PASS strict graphics, misses and completed translation/native compilation gates')

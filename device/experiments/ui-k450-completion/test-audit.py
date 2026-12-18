#!/usr/bin/env python3
from pathlib import Path
from runpy import run_path
import zlib

a=run_path(str(Path(__file__).with_name("audit-k450.py")))
expected=a["expected_unorm"]
foot=[(0,0,0,65535),(65535,0,0,65535),(0,65535,0,65535),(65535,65535,0,65535)]
assert expected(foot,.375,.375,4,4,1,1,0)==(0,0,0,0x3c00)
assert expected(foot,.5,.5,4,4,1,1,1)==(0x3800,0x3800,0,0x3c00)
assert expected(foot,.1,.1,4,4,1,1,1) is None
raw=bytes(64*192*8)
z=zlib.compress(raw)
fnv=a["fnv"]
head=f"K450 DATA c=7 op=38 role=small-after-first raw={len(raw)} z={len(z)} tag={fnv(raw):08x} ztag={fnv(z):08x}\n"
data="".join(f"K450 HEX c=7 op=38 role=small-after-first off={i} {z[i:i+64].hex()}\n" for i in range(0,len(z),64))
assert a["read_payloads"](head+data)[1][7,38,"small-after-first"]==raw
assert not a["read_payloads"](head+data.replace("off=0","off=1"))[1]
assert not a["read_payloads"](head+data[:-3])[1]
slots={18:"cache build=K450-Active mode=COLD start=10",
       20:"cache snapshot=snap-"+"a"*32+" restored=none",
       21:"cache COLD_READY mode=COLD end=20 files=0/0",
       22:"graphics at=30 init_end=20 COLD_READY mode=COLD",
       23:"cache kind=0 first=40 hit=2 miss=3 mem=1 air=3",
       24:"cache kind=1 first=35 hit=0 miss=4 mem=0 air=0"}
assert a["cold_status"](slots,"")
assert not a["cold_status"](slots,"NOT_VERIFIED_COLD")
slots[22]="graphics at=19 init_end=20 COLD_READY mode=COLD"
assert not a["cold_status"](slots,"")
print("PASS independent linear/nearest oracle, complete compressed texture checks, partial/corrupt rejection and retained cold-order checks")

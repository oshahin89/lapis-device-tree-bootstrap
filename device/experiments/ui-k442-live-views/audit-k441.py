#!/usr/bin/env python3
"""Validate complete K441 retained outcomes and raw regression evidence."""
import argparse
from collections import Counter
import hashlib
from pathlib import Path
import re
from runpy import run_path

root = Path(__file__).resolve().parents[1]
records = run_path(str(root / "ui-k439-display/read-retained.py"))["decode"]
audit = run_path(str(root / "ui-k439-display/audit-k438.py"))
blur = run_path(str(root.parent / "research/idroid/audit-blur-trace.py"))["audit"]


def main(path):
    data = path.read_bytes()
    assert len(data) == 4198400
    assert hashlib.sha256(data).hexdigest() == "14cf7fed7d4671f903d98954dd9d25d6bb48a111d06a0ff0f73feb0d3b4500dd"
    total, flushes, rows = records(data)
    assert (total, flushes) == (3518019, 427)
    assert rows[31] == "K441 production Valhall TEX_FETCH table=7"
    for i in range(8):
        assert rows[i] == f"mip={17+i} tex={i//4} samp=0 clamp=0/{i&2} near={i&1} lod=1 px=3400/3400/3400 bad=0/0"
    modes = [f"--lod-{n}" for n in range(17,25)] + ["--mip-fetch", "--mip-chain",
             "--lod-12", "--lod-13", "--lod-14", "--lod-15", "--lod-16", "--native-control",
             "--store-only", "--rt2-bgra", "--rt2-xr"]
    for i, mode in enumerate(modes):
        assert re.fullmatch(rf"mode={mode} spawn=0 wait=1 status=0 timeout=0 sec=\d+", rows[i+8])
    assert rows[27] == "groups create=22 destroy=21 retired=0 tail=36 recycled=573"
    assert 28 not in rows and rows[29].endswith("-mask=f")
    assert rows[30] == "fetch near=0 lod0-2-pass-mask=7"
    log, wrapped, count = audit["decode"](path)
    assert not wrapped and count == flushes
    for mode in modes:
        child = log.split("LAPIS ISOLATED BEGIN " + mode + "\n",1)[1].split("LAPIS ISOLATED EXIT",1)[0]
        if mode.startswith("--lod-"):
            assert f"LOD ORACLE case={int(mode[-2:])} spatial_bad=0 uniform_bad=0 lanes=1024" in child
        if mode.startswith("--mip-"):
            assert "MIP FAIL" not in child
            if mode == "--mip-chain":
                assert len(re.findall(r"(?m)^MIP CASE ", child)) == 4
            else:
                assert child.count("MIP PASS stage=fetch level=") == 3
    print("PASS header, matrix, all 19 child exits, five centered oracles, original fetch/chain")
    print("Scroll lines", sum("SBIconScrollView" in line for line in log.splitlines()))
    offsets = re.findall(r"view SBIconScrollView offset ([^,]+),", log)
    assert all(x in offsets for x in ("414.00","404.67","131.67"))
    samples = [m for m in audit["PRESENT"].finditer(log) if m[6] == "1" and m[7] == "0"]
    print("Sustain tuples", len(samples), Counter((m[3],m[4],m[5]) for m in samples))
    print("Exact wait/source/presentation joins", len(list(audit["join"](log))))
    print("Live named passes, wrapper-only alias hints, destination levels", blur(log)[:3])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    main(parser.parse_args().capture)

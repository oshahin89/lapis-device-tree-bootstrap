#!/usr/bin/env python3
"""Compare known BGRA patterns with pixels sampled from the framebuffer mapping."""
import argparse
from collections import Counter
from pathlib import Path
import re
from runpy import run_path

k439 = Path(__file__).resolve().parents[1] / "ui-k439-display"
decode_records = run_path(str(k439 / "read-retained.py"))["decode"]
audit = run_path(str(k439 / "audit-k438.py"))
PHASE = re.compile(r"pattern (cpu|gpu) quadrant=([03]) sid=(\d+) swap-range=(\d+)-(\d+) source=verified")


def expected_tag(quadrant):
    tag = 2166136261
    for y in range(12):
        for x in range(12):
            lit = (x >= 6) == bool(quadrant & 2) and (y >= 6) == bool(quadrant & 1)
            tag = ((tag ^ (0xFF204080 if lit else 0xFF000000)) * 16777619) & 0xFFFFFFFF
    return f"{tag:08x}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    args = parser.parse_args()
    _, _, records = decode_records(args.capture.read_bytes())
    log, _, _ = audit["decode"](args.capture)
    samples = list(audit["PRESENT"].finditer(log))
    for i in range(4):
        phase = PHASE.fullmatch(records.get(i, ""))
        if not phase:
            print(f"Phase {i}: no completed pattern submission record")
            continue
        expected = expected_tag(int(phase[2]))
        sid, low, high = map(int, phase.groups()[2:])
        # Range alone can include a concurrent SpringBoard frame. Require
        # the phase's dedicated and retained IOSurface ID as well.
        sampled = Counter((row[4], row[5], row[7]) for row in samples
                          if int(row[3]) == sid and low <= int(row[1]) <= high and row[6] == "1")
        print(f"Phase {i} {phase[1]} Q{phase[2]} expected={expected} "
              f"source/mapped/late={dict(sampled)} matching={sampled[expected, expected, '0']}")


if __name__ == "__main__":
    main()

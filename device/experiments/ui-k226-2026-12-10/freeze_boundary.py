#!/usr/bin/env python3
"""Compare changing frames and a constant XR tail without exposing raw logs."""
import argparse
from collections import Counter
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
for family in ("ui-k222-2026-12-10", "ui-k224-2026-12-10"):
    sys.path.insert(0, str(HERE.parent / family))
from trace_summary import FRAME, TARGET, ring
from handoff_summary import HANDOFF


def analyze(log):
    frames = sorted((int(t), int(f), int(sid), raw, packed, expected)
                    for f, t, packed, _, _, sid, raw, expected in FRAME.findall(log)
                    if int(raw, 16))
    if not frames:
        print("No usable XR samples (CPU control, disabled trace, or incomplete capture).")
        return
    first = len(frames) - 1
    while first and frames[first - 1][3] == frames[-1][3]:
        first -= 1
    tail = frames[first:]
    start, end = tail[0][0], tail[-1][0]
    last_different = frames[first - 1][:2] if first else None
    print(f"last_different_us_and_swap={last_different}")
    print(f"tail_start_us={start} swap={tail[0][1]} end_us={end} samples={len(tail)}")
    print(f"tail_surfaces={sorted({f[2] for f in tail})} conversion_mismatches="
          f"{sum(f[4] != f[5] for f in tail if int(f[5], 16))}")
    targets = [(int(t), f == "1" and r == "0" and failed == "0")
               for _, t, f, r, failed, *_ in TARGET.findall(log)]
    handoff = []
    for match in HANDOFF.finditer(log):
        role, _, done, _, _, _, draws, _, skipped, errors, _, _ = match.groups()
        if role == "B":
            handoff.append(tuple(map(int, (done, draws, skipped, errors))))
    for label, lo, hi in (("before", start - 5_000_000, start),
                          ("first", start, min(start + 5_000_000, end + 1)),
                          ("rest", start + 5_000_000, end + 1)):
        if lo >= hi:
            continue
        k = [ok for at, ok in targets if lo <= at < hi]
        h = [(draws, skips, errors) for at, draws, skips, errors in handoff
             if lo <= at < hi]
        print(f"{label}: completions={len(k)} fenced_ok={sum(k)} "
              f"handoff={len(h)} draws={dict(sorted(Counter(x[0] for x in h).items()))} "
              f"omissions={sum(x[1] for x in h)} draw_errors={sum(x[2] for x in h)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture")
    args = parser.parse_args()
    analyze(ring(args.capture)[0])

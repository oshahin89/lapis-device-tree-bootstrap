#!/usr/bin/env python3
"""Pair a k223 scratch read with nearby samples of the same display surface."""
import argparse
from bisect import bisect_left
from collections import Counter, defaultdict
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "ui-k222-2026-12-10"))
from trace_summary import FRAME, ring

PROBE = re.compile(r"tl: R sid (\d+) at (\d+) done (\d+) tag ([0-9a-f]{8}) jobs (\d+) rc (-?\d+)")
TILE = re.compile(FRAME.pattern + r" tile ([0-9a-f]{8})")


def compare(log, low=0, high=10**18, tolerance=250000):
    history = defaultdict(list)
    for match in TILE.finditer(log):
        _, ts, _, _, _, sid, _, _, tile = match.groups()
        if int(tile, 16):
            history[int(sid)].append((int(ts), tile))
    for seq in history.values():
        seq.sort()
    times = {sid: [t for t, _ in seq] for sid, seq in history.items()}
    out = Counter()
    rows = []
    for sid, when, done, tag, jobs, rc in PROBE.findall(log):
        sid, when, done, jobs, rc = map(int, (sid, when, done, jobs, rc))
        if not low <= when <= high:
            continue
        confidence = "jobs-observed" if jobs else "no-observed-jobs"
        if rc:
            out[f"read_error_{rc}"] += 1
            continue
        seq = history[sid]
        tt = times.get(sid, [])
        j = bisect_left(tt, when)
        before = seq[j - 1] if j and when - seq[j - 1][0] <= tolerance else None
        after = seq[j] if j < len(seq) and seq[j][0] - when <= tolerance else None
        if not (before and after):
            result = "unbracketed"
        elif before[1] != after[1]:
            result = "display-changing"
        else:
            result = "same" if tag == before[1] else "different"
        out[(confidence, result)] += 1
        rows.append((sid, when, done, jobs, result))
    return out, rows


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture")
    p.add_argument("--start", type=float, default=0)
    p.add_argument("--end", type=float, default=1e12)
    a = p.parse_args()
    log, wrapped, flushes = ring(a.capture)
    events, rows = compare(log, a.start * 1e6, a.end * 1e6)
    print(f"wrapped={wrapped} flushes={flushes} probes={sum(events.values())}")
    for key, n in events.items():
        print(key, n)
    for sid, at, done, jobs, result in rows:
        print(f"sid={sid} at={at / 1e6:.6f}s read_latency={(done - at) / 1000:.3f}ms jobs={jobs} {result}")
    print("Bracketing uses the same surface ID and nearby times, not an exact frame serial.")


if __name__ == "__main__":
    main()

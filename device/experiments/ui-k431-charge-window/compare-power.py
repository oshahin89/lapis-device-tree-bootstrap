#!/usr/bin/env python3
"""Compare producer and presented pixels around observed power-source reports."""
import argparse
from bisect import bisect_left
from collections import defaultdict
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "ui-k430-sustained-present"))
from summarize import XR, changes, frames, read_log


POWER = re.compile(r"content power at (\d+) old (-?\d+) new ([01]) status (\d+)")
PACKED = re.compile(r"&w3r|MTLPixelFormatBGR10_XR|(?:pixel format|fmt) 55[45]\b", re.I)


def matches(text, records, horizon=100000):
    """Yield nearest producer observations on the same SID within the horizon.
    A same-SID completion is a candidate correlation, not proof of same-frame ownership.
    """
    timestamps, tags = defaultdict(list), defaultdict(list)
    for sid, end, tag in sorted((int(m[1]), int(m[5]), m[6]) for m in XR.finditer(text)):
        timestamps[sid].append(end)
        tags[sid].append(tag)
    for frame in records:
        ts = timestamps[frame.sid]
        i = bisect_left(ts, frame.time)
        candidates = [j for j in (i - 1, i) if 0 <= j < len(ts) and abs(ts[j] - frame.time) <= horizon]
        if candidates:
            j = min(candidates, key=lambda k: abs(ts[k] - frame.time))
            yield frame, ts[j] - frame.time, tags[frame.sid][j]


def compare(text):
    records = list(frames(text))
    edges = [tuple(map(int, m.groups())) for m in POWER.finditer(text)]
    print(f"Joined swaps {len(records)}; packed formats in trace: {len(PACKED.findall(text))}")
    print("Same-SID changes:", dict(changes(records)))
    if not edges:
        print("No timestamped charger reports")
    for at, old, new, status in edges:
        print(f"Power report {at / 1e6:.3f}s: {old} -> {new}, status {status}")
        selected = [r for r in records if at - 3000000 <= r.time <= at + 8000000]
        near = {f.swap: (delta, tag) for f, delta, tag in matches(text, selected)}
        for frame in selected:
            delta, tag = near.get(frame.swap, (None, "unknown"))
            print(f"  {frame.time / 1e6:.3f}s swap={frame.swap} sid={frame.sid} producer={tag}"
                  f" delta_us={delta} source={frame.source} rgb={frame.rgb} panel={frame.panel} {frame.groups}")
        print("  Same-SID changes:", dict(changes(selected)))


def self_test():
    def xr(sid, end, tag):
        return f"tl: X sid {sid} c {end - 5} d {end - 2} at {end - 1} end {end} pitch 9984 status 0 seed 1/1 tag {tag}\n"

    text = ("content power at 1000000 old 0 new 1 status 1\n"
            "content swap 42 sid 3 layer 0 at 1000100 fmt 26773461 tag 1234abcd\n"
            "content sustain swap 42 at 1000200 sid 3 rgb 7c7c7c7c panel 20202020 graphics 1\n")
    text += xr(3, 900000, "deadbeef") + xr(3, 1000150, "1234abcd") + xr(1, 1000199, "deaf0000")
    assert POWER.search(text).groups() == ("1000000", "0", "1", "1")
    frame, offset, tag = next(matches(text, list(frames(text))))
    assert frame.swap == 42 and offset == -50 and tag == frame.source
    assert not list(matches(text, list(frames(text)), horizon=10))
    assert not PACKED.search(text)
    assert PACKED.search("refused &w3r")
    print("PASS power events, candidate producer/swap timing, SID filtering and packed XR detection")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("captures", type=Path, nargs="*")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
    for capture in args.captures:
        print(capture)
        compare(read_log(capture))

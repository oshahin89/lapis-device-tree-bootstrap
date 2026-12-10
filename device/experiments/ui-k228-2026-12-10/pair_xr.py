#!/usr/bin/env python3
"""Compare candidate same-surface observations without printing raw log records."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ui-k222-2026-12-10"))
from trace_summary import FRAME, TARGET, ring

X = re.compile(r"^tl: X sid (\d+) c (\d+) d (\d+) at (\d+) end (\d+) pitch (\d+) "
               r"status (\d+) seed (\d+)/(\d+) tag ([0-9a-f]{8})$", re.M)
V = re.compile(r"tl: v (\d+) ready (\d+) shown \d+ done \d+ composed (\d+)")
WINDOW = 200_000


def compare(log):
    counts = Counter()
    frame_times = {int(f): (int(ready), int(composed)) for f, ready, composed in V.findall(log)}
    frames, writes = defaultdict(list), defaultdict(list)
    for f, at, _, _, _, sid, tag, _ in FRAME.findall(log):
        f, at, sid = map(int, (f, at, sid))
        if int(tag, 16) and f in frame_times:
            ready, composed = frame_times[f]
            if ready <= composed <= at + 2:
                frames[sid].append((ready, at, f, tag))
    for c, done, fence, rc, fail, _, _, omit, ids in TARGET.findall(log):
        for token in ids.split():
            sid, flags = token.split(":")
            if sid != "0":
                writes[int(sid)].append((int(c), int(done), (fence, rc, fail, omit) == ("1", "0", "0", "0")))
    for sid, c, done, at, end, pitch, status, seed0, seed1, tag in X.findall(log):
        sid, c, done, at, end, pitch, status, seed0, seed1 = map(
            int, (sid, c, done, at, end, pitch, status, seed0, seed1))
        counts["producer_records"] += 1
        if status or seed0 != seed1 or not 0 < c <= done <= at <= end or pitch < 9936:
            counts["unusable_producer"] += 1
            continue
        origin = [b for b in writes[sid] if b[0] == c and 0 <= done - b[1] <= 10_000 and b[2]]
        if len(origin) != 1:
            counts["no_unique_traced_submission"] += 1
            continue
        possible = sorted(f for f in frames[sid] if 0 <= f[0] - end <= WINDOW)
        if not possible:
            counts["no_ordered_presenter"] += 1
            continue
        ready, frame_at, _, panel = possible[0]
        # A later commit is conservatively rejected even if it retired late.
        if any(c < stamp <= frame_at for stamp, _, _ in writes[sid]):
            counts["intervening_traced_commit"] += 1
            continue
        counts["ordered_candidate_match" if tag == panel else "ordered_candidate_mismatch"] += 1
    return counts


def self_test():
    def sample(extra="", tag="12345678", ready=120, last=130, status=0):
        return ("tl: K c 90 d 100 f 1 r 0 fail 0 ops 16 subs 1 omit 0 targets 1:1\n"
                + extra + f"tl: X sid 1 c 90 d 101 at 102 end 110 pitch 9984 status {status} seed 3/3 tag 12345678\n"
                f"tl: v 1 ready {ready} shown {ready} done 131 composed 129\n"
                f"tl: pixels 1 at {last} input 00112233 inputID 3 src 00000000 fbmem 33445566 "
                f"dim 256 surf0 1 gen0 0 layers 1 xr {tag} expected 00112233\n")
    assert compare(sample())["ordered_candidate_match"] == 1
    assert compare(sample(tag="22345678"))["ordered_candidate_mismatch"] == 1
    assert compare(sample(ready=100))["no_ordered_presenter"] == 1
    assert compare(sample(status=4))["unusable_producer"] == 1
    assert compare(sample("tl: K c 124 d 140 f 1 r 0 fail 0 ops 16 subs 1 omit 0 targets 1:1\n"))[
        "intervening_traced_commit"] == 1
    assert not compare("")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", nargs="?")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        print("pairing self-test passed")
    if args.capture:
        counts = compare(ring(args.capture)[0])
        for key, n in sorted(counts.items()):
            print(key, n)
        if not counts.get("ordered_candidate_match") and not counts.get("ordered_candidate_mismatch"):
            print("No ordered candidate; this run does not localize stale content.")

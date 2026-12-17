#!/usr/bin/env python3
"""Analyze bounded same-frame XR cache witnesses without printing raw logs."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re
import struct

PAIR = re.compile(
    r"^xr cache pair swap (\d+) sid (\d+) at (\d+) end (\d+) pitch (\d+) off (\d+) "
    r"seed (\d+)/(\d+) groupchanged ([\da-f]+) tags ([\da-f]{8})/([\da-f]{8}) "
    r"([\da-f]{8})/([\da-f]{8})$", re.M)


def decode(p):
    data = p.read_bytes()
    magic, version, size, total, flushes = struct.unpack_from("<8sIIQQ", data)
    if magic != b"SWEETLOG" or version != 1 or size != 4194304 or len(data) != 4096+size:
        raise ValueError("incomplete or unrecognized SWEETLOG")
    body = data[4096:]
    offset = total % size
    body = body[offset:] + body[:offset] if total >= size else body[:total]
    return body.decode(errors="replace"), total >= size, flushes


def summary(log):
    results = Counter()
    per_surface = defaultdict(set)
    times = []
    for swap, sid, start, end, pitch, offset, seed0, seed1, seq_changed, a, ar, b, br in PAIR.findall(log):
        if not (int(swap) and int(sid) and 70_000_000 <= int(start) <= 175_000_000
                and int(end) >= int(start) and int(pitch) >= 9936 and int(pitch) % 64 == 0
                and int(offset) % 64 == 0):
            results["invalid"] += 1
        elif seed0 != seed1 or int(seq_changed, 16) or a != ar or b != br:
            results["unstable_or_raced"] += 1
        else:
            results["stable_changed" if a != b else "stable_equal"] += 1
            times.append(int(start)/1e6)
            per_surface[int(sid)].add((a, b))
    return results, {sid: len(tags) for sid, tags in sorted(per_surface.items())}, times


def self_test():
    text = "xr cache pair swap 20 sid 1 at 90000000 end 90000030 pitch 9984 off 0 seed 2/2 groupchanged 0 tags aaaaaaaa/aaaaaaaa bbbbbbbb/bbbbbbbb"
    assert summary(text)[0] == {"stable_changed": 1}
    assert summary(text.replace("bbbbbbbb", "aaaaaaaa"))[0] == {"stable_equal": 1}
    assert summary(text.replace("groupchanged 0", "groupchanged 2"))[0] == {"unstable_or_raced": 1}
    assert summary(text.replace("2/2", "2/3"))[0] == {"unstable_or_raced": 1}
    assert summary(text.replace("pitch 9984", "pitch 9985"))[0] == {"invalid": 1}
    assert not summary("no captured samples")[0]


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture", type=Path, nargs="?")
    p.add_argument("--self-test", action="store_true")
    args = p.parse_args()
    if args.self_test:
        self_test()
        print("witness fixtures passed")
    if args.capture:
        log, wrapped, flushes = decode(args.capture)
        counts, surfaces, times = summary(log)
        print(f"wrapped={wrapped} flushes={flushes} counts={dict(counts)} distinct_pairs_per_surface={surfaces}")
        print(f"valid_sample_times={min(times):.3f}–{max(times):.3f}s" if times else
              "No stable pair; absence is inconclusive.")

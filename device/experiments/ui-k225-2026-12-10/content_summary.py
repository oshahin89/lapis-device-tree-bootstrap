#!/usr/bin/env python3
"""Pair stable CPU samples around fenced producer/consumer batches."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re
import struct

Q = re.compile(
    r"^tl: Q ([PC]) sid (\d+) c (\d+) d (\d+) at (\d+) end (\d+)"
    r" status (\d+) seed (\d+)/(\d+) tag ([0-9a-f]{8}) var (\d+) lit (\d+)$",
    re.MULTILINE,
)


def read_ring(path):
    data = Path(path).read_bytes()
    magic, version, size, total, _ = struct.unpack_from("<8sIIQQ", data)
    if (magic, version, size, len(data)) != (b"SWEETLOG", 1, 4194304, 4198400):
        raise ValueError("invalid SWEETLOG")
    ring = data[4096:]
    offset = total % size
    return (ring[offset:] + ring[:offset] if total >= size else ring[:total]).decode(errors="replace")


def summary(log, max_age_us=2_500_000):
    producers = defaultdict(list)
    consumers = []
    counts = Counter()
    for m in Q.finditer(log):
        kind, sid, commit, done, start, end, status, seed0, seed1, tag, varied, lit = m.groups()
        c, d, a, b, status, v, l = map(int, (commit, done, start, end, status, varied, lit))
        counts[f"{kind}_status_{status}"] += 1
        if status != 0 or not (c <= d <= a <= b and seed0 == seed1 and v <= 63 and l <= 64):
            continue
        if kind == "P":
            producers[sid].append((b, seed0, tag))
        else:
            consumers.append((sid, c, seed0, tag))
    for sid, c, seed, tag in consumers:
        candidates = [p for p in producers[sid] if 0 <= c - p[0] <= max_age_us]
        if not candidates:
            counts["consumer_without_earlier_producer_sample"] += 1
            continue
        _, ps, pt = max(candidates, key=lambda p: p[0])
        counts["paired_seed_changed" if ps != seed else
               "paired_same_tag" if pt == tag else "paired_different_tag"] += 1
    return counts


def main():
    cmd = argparse.ArgumentParser(description=__doc__)
    cmd.add_argument("capture")
    args = cmd.parse_args()
    result = summary(read_ring(args.capture))
    if not result:
        print("No paired-content trace records.")
    for k, v in sorted(result.items()):
        print(k, v)
    print("A pair is temporal evidence from one CPU-visible alias, not proof of GPU sampling.")


if __name__ == "__main__":
    main()

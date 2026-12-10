#!/usr/bin/env python3
"""Aggregate k224 metadata; no pixels or private raw log lines are printed."""
import argparse
from collections import Counter
from pathlib import Path
import re
import struct

HEADER = struct.Struct("<8sIIQQ")
HANDOFF = re.compile(
    r"^tl: H ([BPS]) c (\d+) d (\d+) f ([01]) r (-?\d+) fail ([01])"
    r" n (\d+)/(\d+)/(\d+)/(\d+) extra (\d+)((?: [DCSE](?::\d+){6})+)$",
    re.MULTILINE,
)


def read_ring(path):
    data = Path(path).read_bytes()
    magic, version, size, total, _ = HEADER.unpack_from(data)
    if (magic, version, size, len(data)) != (b"SWEETLOG", 1, 4194304, 4198400):
        raise ValueError("invalid SWEETLOG")
    ring = data[4096:]
    offset = total % size
    body = ring[offset:] + ring[:offset] if total >= size else ring[:total]
    return body.decode(errors="replace"), total >= size


def summaries(log, start=0, end=10**15, source=None, target=None):
    batches, edges = Counter(), Counter()
    for m in HANDOFF.finditer(log):
        role, _, done, f, rc, fail, nd, nc, ns, ne, extra, relations = m.groups()
        if not start <= int(done) <= end:
            continue
        found = []
        for relation in relations.split():
            kind, dst, src, slot, fallback, _, dont_store = relation.split(":")
            if source is not None and int(src) != source:
                continue
            if target is not None and int(dst) != target:
                continue
            found.append((kind, slot, fallback, dont_store))
        if not found:
            continue
        fenced_ok = f == "1" and rc == "0" and fail == "0"
        batches[role, "fenced_ok" if fenced_ok else "other"] += 1
        batches[role, "with_overflow"] += int(int(extra) > 0)
        if source is None and target is None:
            for kind, n in zip("DCSE", (nd, nc, ns, ne)):
                batches[role, f"ops_{kind}"] += int(n)
        for kind, slot, fallback, dont_store in found:
            shape = "no_fragment_slot" if slot == "31" else "offered_fragment_slot"
            edges[role, kind, shape, f"fallback={fallback}", f"dont_store={dont_store}"] += 1
    return batches, edges


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture")
    parser.add_argument("--start", type=float, default=0.0)
    parser.add_argument("--end", type=float, default=1e9)
    parser.add_argument("--source", type=int)
    parser.add_argument("--target", type=int)
    a = parser.parse_args()
    log, wrapped = read_ring(a.capture)
    print(f"wrapped={wrapped}")
    if re.search(r"^tl: H cap ", log, re.MULTILINE):
        print("At least one role reached its capture cap.")
    batches, edges = summaries(log, a.start * 1e6, a.end * 1e6, a.source, a.target)
    if not edges:
        print("No matching usable metadata; not proof that no such draw occurred.")
    for counter in batches, edges:
        for key, value in sorted(counter.items()):
            if value:
                print(*key, value)


if __name__ == "__main__":
    main()

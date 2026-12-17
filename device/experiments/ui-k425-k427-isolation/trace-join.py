#!/usr/bin/env python3
"""Join producer -> batch/sequence -> presenter without treating CPU reads as GPU probes."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ui-k418-present-cache"))
from analyze import decode, summary


def records(pattern, s):
    # Some valid fragments concatenate when two console writers interleave.
    return re.findall(r"\b" + pattern, s)


def joined(s):
    swaps = defaultdict(set)
    for swap, sid, layer, ts, fmt, tag in records(
        r"content swap (\d+) sid (\d+) layer (\d+) at (\d+) fmt ([0-9a-f]{8}) tag ([0-9a-f]{8})", s
    ):
        if fmt == "26773461" and layer == "0":
            swaps[(swap, sid)].add((int(ts), tag))
    seq = defaultdict(set)
    for c, op, batch, group, n, result in records(
        r"content submit c (\d+) op (\d+) batch (\d+) group (\d+) seq (\d+) result (-?\d+)", s
    ):
        if result == "0":
            seq[group, n].add((c, batch))
    masks = {(c, batch) for c, batch, mask in records(
        r"content batch c (\d+) op \d+ batch (\d+) attached [0-9a-f]+ writeback ([0-9a-f]+)", s
    ) if int(mask, 16) & 1}
    outputs = defaultdict(set)
    for c, sid, t, fmt, before, after, status, valid, tag in records(
        r"content output c (\d+) sid (\d+) at (\d+) fmt ([0-9a-f]{8}) seed (\d+)/(\d+) result (-?\d+) valid (\d+) tag ([0-9a-f]{8})", s
    ):
        if fmt == "26773461" and status == "0" and before == after and valid == "1":
            outputs[c, sid].add((int(t), tag))
    out = set()
    for swap, sid, group, n, status, wait in records(
        r"content swapwait (\d+) sid (\d+) group (\d+) seq (\d+) result (-?\d+) at (\d+)", s
    ):
        candidates = seq[group, n]
        if status != "0" or len(candidates) != 1 or len(swaps[swap, sid]) != 1:
            continue
        c, batch = next(iter(candidates))
        t, tag = next(iter(swaps[swap, sid]))
        witness = outputs[c, sid]
        if (c, batch) not in masks or len(witness) != 1:
            continue
        p, source = next(iter(witness))
        if 0 <= t - p <= 20_000 and 0 <= t - int(wait) <= 20_000:
            out.add((int(swap), int(sid), int(c), int(n), source == tag))
    return sorted(out)


def self_test():
    f = ("trace content submit c 100 op 8 batch 2 group 1 seq 3 result 0\n"
         "content batch c 100 op 8 batch 2 attached 07 writeback 07\n"
         "content output c 100 sid 1 at 200 fmt 26773461 seed 1/1 result 0 valid 1 tag 00001111\n"
         "interleaved:content swapwait 5 sid 1 group 1 seq 3 result 0 at 210\n"
         "content swap 5 sid 1 layer 0 at 220 fmt 26773461 tag 00001111\n")
    assert joined(f) == [(5, 1, 100, 3, True)]
    for a, b in (("seed 1/1", "seed 1/2"), ("wait 5 sid 1", "wait 5 sid 2"),
                 ("group 1 seq 3 result 0 at", "group 2 seq 3 result 0 at"),
                 ("writeback 07", "writeback 06"), ("at 220 fmt", "at 20201 fmt"),
                 ("valid 1", "valid 0")):
        assert not joined(f.replace(a, b))
    assert joined(f.replace("at 220 fmt 26773461 tag 00001111", "at 220 fmt 26773461 tag 00002222")) == [(5, 1, 100, 3, False)]
    assert not joined(f + "content submit c 101 op 8 batch 2 group 1 seq 3 result 0\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("logs", nargs="*", type=Path)
    p.add_argument("--self-test", action="store_true")
    args = p.parse_args()
    if args.self_test:
        self_test()
    for log in args.logs:
        s, wrapped, flushes = decode(log)
        good = Counter(records(r"tl: X sid (\d+) c \d+ d \d+ .*?status 0 seed \d+/\d+ tag ([a-f0-9]{8})", s))
        print(log.name, "wrapped", wrapped, "flushes", flushes)
        print("paired cache checks", dict(summary(s)[0]), "completed producer tags", dict(good))
        print("sequence-correlated CPU witnesses", joined(s))
        print("Store consumer matches", len(records(r"MATCH consumer phase \d+(?! \()", s)),
              "live input matches", len(records(r"MATCH buffer input", s)),
              "suite exits", records(r"LAPIS CONTENT TEST EXIT (\d+)", s),
              "test signals", records(r"exec: lapis_content_test\[\d+\] ends by signal (\d+)", s))

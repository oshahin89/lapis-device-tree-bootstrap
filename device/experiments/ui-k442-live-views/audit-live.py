#!/usr/bin/env python3
"""Correlate bound views with owned RTs, preserving the unresolved LOD boundary."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re
from runpy import run_path

root = Path(__file__).resolve().parents[1]
records = run_path(str(root / "ui-k439-display/read-retained.py"))["decode"]
decode = run_path(str(root / "ui-k439-display/audit-k438.py"))["decode"]
VIEW = re.compile(r"K442 VIEW c=(\d+) op=(\d+) slot=(\d+) res=(\S+) view=(\S+) bo=(\d+) gen=(\d+) base=(\w+) desc=(\w+) mip=(\d+)-(\d+) layer=(\d+)-(\d+) fmt=(\d+) target=(\d+) alias=(\w+)")
RT = re.compile(r"K442 RT c=(\d+) op=(\d+) slot=(\d+) res=(\S+) bo=(\d+) gen=(\d+) level=(\d+) layer=(\d+)-(\d+) fmt=(\d+)")


def classify(view, target):
    if view[6:8] != target[5:7]:
        return "distinct BO generation"
    if view[4] != target[4]:
        kind = "same BO, distinct resources"
    else:
        kind = "same BO and resource"
    mip = int(target[7])
    if mip < int(view[10]) or mip > int(view[11]):
        return kind + ", attachment outside view mip range"
    if int(target[9]) < int(view[12]) or int(target[8]) > int(view[13]):
        return kind + ", attachment outside view layer range"
    return kind + ", attachment inside view range; selected mip/layer unknown"


def main(path):
    total, flushes, fixed = records(path.read_bytes())
    log, wrapped, _ = decode(path)
    print("Payload", total, "flushes", flushes, "wrapped", wrapped)
    for slot, value in fixed.items():
        print(slot, value)
    targets = defaultdict(set)
    for m in RT.finditer(log):
        targets[m[1],m[2]].add(m.groups())
    counts = Counter()
    ambiguous = 0
    for v in VIEW.finditer(log):
        # Do not join same-op records if an effective target changes.
        per_slot = defaultdict(list)
        for t in targets[v[1],v[2]]:
            per_slot[t[2]].append(t)
        for group in per_slot.values():
            if len(group) != 1:
                ambiguous += 1
                continue
            counts[classify((None,*v.groups()), (None,*group[0]))] += 1
    print("Bound-view/target joins", dict(counts), "ambiguous target slot keys", ambiguous)
    print("Effective selected LOD, pixel correctness and fence causality require separate evidence.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    main(parser.parse_args().capture)

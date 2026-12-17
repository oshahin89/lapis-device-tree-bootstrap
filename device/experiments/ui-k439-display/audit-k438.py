#!/usr/bin/env python3
"""Summarize K438 display evidence with exact swap joins and ordered call brackets."""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ui-k418-present-cache"))
from analyze import decode  # noqa: E402

COMMAND = re.compile(r"tl: K c \d+ d \d+ f (\d+) r (-?\d+) fail (\d+) ops \d+ subs \d+ omit (\d+)")
XR = re.compile(r"tl: X sid (\d+) c \d+ d \d+ at \d+ end \d+ pitch \d+ status (\d+) seed (\d+/\d+) tag (\w+)")
WAIT = re.compile(r"content swapwait (\d+) sid (\d+) group \d+ seq \d+ result (-?\d+) at (\d+)")
SWAP = re.compile(r"content swap (\d+) sid (\d+) layer \d+ at (\d+) fmt \w+ tag (\w+)")
PRESENT = re.compile(r"content sustain swap (\d+) at (\d+) sid (\d+) rgb (\w+) panel (\w+) graphics (\d+) late (\d+)")
CALL = re.compile(r"^LAPIS CALL: call (\d+): (RING|answered on the screen)", re.M)


def indexed(pattern, log):
    records = defaultdict(list)
    for record in pattern.finditer(log):
        records[record[1]].append(record)
    return records


def join(log):
    waits, swaps, presents = (indexed(pattern, log) for pattern in (WAIT, SWAP, PRESENT))
    for identifier, records in presents.items():
        if not len(records) == len(waits[identifier]) == len(swaps[identifier]) == 1:
            continue
        wait, swap, present = waits[identifier][0], swaps[identifier][0], records[0]
        if wait[3] == "0" and present[6] == "1" and wait[2] == swap[2] == present[3]:
            if int(wait[4]) <= int(swap[3]) <= int(present[2]):
                yield present, (present[3], swap[4], present[4], present[5], present[7])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    args = parser.parse_args()
    log, wrapped, flushes = decode(args.capture)
    joined = list(join(log))
    print("wrapped", wrapped, "flushes", flushes)
    print("GPU summaries (fence, result, failed, omitted)", dict(Counter(COMMAND.findall(log))))
    print("XR records", len(XR.findall(log)))
    print("Wait/swap/memory triples (surface, XR, converted, panel, late)",
          dict(Counter(value for _, value in joined)))
    for call in CALL.finditer(log):
        before = [(r[1], r[2], v[0]) for r, v in joined if r.start() < call.start()]
        after = [(r[1], r[2], v[0]) for r, v in joined if r.start() > call.start()]
        print("call ordinal", call[1], call[2], "neighbor swaps by log order", before[-1:], after[:1])


if __name__ == "__main__":
    main()

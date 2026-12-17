#!/usr/bin/env python3
"""Summarize K429 tests and correlate K430 sparse present-path records."""
import argparse
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
import re
import struct

HEADER = struct.Struct("<8sIIQQ")
PROCESS = re.compile(r"LAPIS ISOLATED (BEGIN|EXIT|SIGNAL|TIMEOUT) --([\w-]+)(?: (\d+))?")
SOURCE = re.compile(r"content swap (\d+) sid (\d+) layer 0 at (\d+) fmt ([\da-f]+) tag ([\da-f]+)")
PRESENT = re.compile(r"content sustain swap (\d+) at (\d+) sid (\d+) rgb ([\da-f]+) panel ([\da-f]+) graphics ([01])")
FENCE = re.compile(r"content swapwait (\d+) sid (\d+) group (\d+) seq (\d+) result (-?\d+) at (\d+)")
XR = re.compile(r"tl: X sid (\d+) c (\d+) d (\d+) at (\d+) end (\d+) pitch \d+ status 0 seed \d+/\d+ tag ([\da-f]+)")


def read_log(path):
    data = path.read_bytes()
    if not data.startswith(b"SWEETLOG"):
        return data.decode(errors="replace")
    _, version, size, total, flushes = HEADER.unpack_from(data)
    if version != 1 or size != 4194304 or len(data) != 4096 + size or not total or not flushes:
        raise ValueError("unexpected SWEETLOG layout")
    ring = data[4096:]
    keep = min(total, size)
    off = (total - keep) % size
    print(f"SWEETLOG {keep} bytes, {flushes} flushes, wrapped={total > size}")
    return (ring[off:] + ring[:off])[:keep].decode(errors="replace")


@dataclass(frozen=True)
class Frame:
    swap: int
    time: int
    sid: int
    source: str
    rgb: str
    panel: str
    groups: tuple


def frames(text):
    by_source = {}
    by_fence = {}
    for record in SOURCE.finditer(text):
        swap, sid, time, _, tag = record.groups()
        by_source[(swap, sid)] = (int(time), tag)
    for record in FENCE.finditer(text):
        swap, sid, group, seq, result, time = record.groups()
        by_fence.setdefault((swap, sid), []).append(tuple(map(int, (group, seq, result, time))))
    for record in PRESENT.finditer(text):
        swap, end, sid, rgb, panel, graphics = record.groups()
        key = swap, sid
        if graphics != "1" or key not in by_source:
            continue
        at, tag = by_source[key]
        end = int(end)
        if not 0 <= end - at < 2000000:
            continue
        groups = tuple((g, seq, r) for g, seq, r, t in by_fence.get(key, ()) if 0 <= at - t < 2000000)
        yield Frame(int(swap), end, int(sid), tag, rgb, panel, groups)


def changes(records):
    counters = Counter()
    previous = {}
    for frame in records:
        older = previous.get(frame.sid)
        if older:
            counters["pairs"] += 1
            counters["source"] += frame.source != older.source
            counters["converted"] += frame.rgb != older.rgb
            counters["panel"] += frame.panel != older.panel
        previous[frame.sid] = frame
    return counters


def suite(text):
    outcomes = {}
    for entry in PROCESS.finditer(text):
        if entry[1] != "BEGIN":
            outcomes[entry[2]] = (entry[1], int(entry[3]) if entry[3] else None)
    return outcomes


def self_test():
    def frame(swap, sid, start, raw, rgb, panel, seq, result=0, graphics=1):
        return (f"content swapwait {swap} sid {sid} group 1 seq {seq} result {result} at {start - 10}\n"
                f"content swap {swap} sid {sid} layer 0 at {start} fmt 26773461 tag {raw}\n"
                f"content sustain swap {swap} at {start + 100} sid {sid} rgb {rgb} panel {panel} graphics {graphics}\n")
    text = frame(1, 1, 1000, "000000aa", "000000bb", "000000cc", 5)
    text += frame(2, 4, 2000, "11", "22", "33", 6)
    text += frame(3, 1, 3000, "000000aa", "000000bb", "000000cc", 7)
    text += frame(4, 1, 4000, "000000aa", "000000bb", "000000cc", 8, graphics=0)
    text += frame(5, 1, 5000, "000000ab", "000000bc", "000000cc", 9, result=-1)
    records = list(frames(text))
    assert [f.swap for f in records] == [1, 2, 3, 5]
    assert records[-1].groups == ((1, 9, -1),)
    assert changes(records) == {"pairs": 2, "source": 1, "converted": 1, "panel": 0}
    assert suite("LAPIS ISOLATED BEGIN --store-only\nLAPIS ISOLATED EXIT --store-only 0\n") == {
        "store-only": ("EXIT", 0)
    }
    print("PASS sparse frame joins, same-SID change counts, disabled graphics and fence outcomes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path, nargs="?")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
    if args.capture:
        text = read_log(args.capture)
        print("Child outcomes:", suite(text))
        print("Defined Store consumer matches:", len(re.findall(r"^MATCH consumer phase \d+$", text, re.M)))
        print("R32 0.5 writer passes:", len(re.findall(r"^R32 RAW PASS stage=writer-only.*covered=0x3f000000$", text, re.M)))
        samples = list(XR.finditer(text))
        if samples:
            print(f"Producer samples: {len(samples)}, last at {int(samples[-1][4]) / 1e6:.3f}s")
        records = list(frames(text))
        print(f"Usable panel observations: {len(records)}")
        if records:
            for f in records:
                print(f"{f.time / 1e6:.3f}s swap={f.swap} sid={f.sid} {f.source}/{f.rgb}/{f.panel} groups={f.groups}")
            print("Same-SID sampled changes:", dict(changes(records)))

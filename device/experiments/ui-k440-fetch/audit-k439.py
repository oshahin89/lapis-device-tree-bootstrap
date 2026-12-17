#!/usr/bin/env python3
"""Check K439's retained sampler/process results and align sampled swaps."""
import argparse
from collections import Counter
import hashlib
from pathlib import Path
import re
from runpy import run_path


k439 = Path(__file__).resolve().parents[1] / "ui-k439-display"
decode_records = run_path(str(k439 / "read-retained.py"))["decode"]
swap_audit = run_path(str(k439 / "audit-k438.py"))
PRESENT = re.compile(
    r"K439 PRESENT swap=(\d+) sid=(\d+) at=(\d+) base=(\S+) staging=(\S+) pitch=(\d+) late=(\d+)"
)
MATRIX = re.compile(
    r"mip=(\d+) tex=(\d+) samp=0 clamp=0/(\d+) near=(\d+) lod=1 "
    r"px=([0-9a-f]{4})/([0-9a-f]{4})/([0-9a-f]{4}) bad=(\d+)/(\d+)"
)
OUTCOME = re.compile(r"mode=(--[a-z0-9-]+) spawn=(\d+) wait=(\d+) status=(\d+) timeout=(\d+) sec=(\d+)")
OFFSETS = re.compile(r"view SBIconScrollView offset (-?\d+\.\d+),")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    args = parser.parse_args()
    data = args.capture.read_bytes()
    total, flushes, records = decode_records(data)
    ring = len(data) - 4096
    print(f"bytes={len(data)} sha256={hashlib.sha256(data).hexdigest()}")
    print(f"ring={ring} total={total} flushes={flushes} overwritten={max(0, total - ring)}")
    for slot in range(8):
        row = MATRIX.fullmatch(records[slot])
        if row is None:
            raise ValueError(f"Missing complete matrix row {slot}")
        case, texture, clamp, near = map(int, row.groups()[:4])
        expected = "3400" if near else "3000"
        bad = "0" if near else "1024"
        if (case, texture, clamp, near) != (17 + slot, slot // 4, slot & 2, slot & 1):
            raise ValueError(f"Unexpected matrix configuration in row {slot}")
        if row.groups()[4:] != (expected, expected, expected, bad, bad):
            raise ValueError(f"Unexpected pixel result in row {slot}: {records[slot]}")
        print(records[slot])
    outcomes = []
    for slot in range(8, 27):
        outcome = OUTCOME.fullmatch(records[slot])
        if outcome is None:
            raise ValueError(f"Missing terminal process outcome {slot}")
        mode, spawn, waited, status, timeout, second = outcome.groups()
        if (spawn, waited, timeout) != ("0", "1", "0") or int(status) not in (0, 256):
            raise ValueError(f"Unexpected process outcome: {outcome[0]}")
        outcomes.append((mode, int(status) >> 8))
    print("Process exits:", outcomes)
    print("Allocator:", records.get(27), "allocation failure:", records.get(28, "absent"))

    log, wrapped, count = swap_audit["decode"](args.capture)
    if wrapped != (total > ring) or count != flushes:
        raise ValueError("Header readers disagree")
    presents = swap_audit["indexed"](PRESENT, log)
    completes = []
    for sustain, value in swap_audit["join"](log):
        rows = presents.get(sustain[1], [])
        if len(rows) == 1:
            row = rows[0]
            if row[2] == sustain[3] and int(row[3]) >= int(sustain[2]) and row[7] == sustain[7]:
                completes.append((sustain, value))
    all_presents = [row for rows in presents.values() for row in rows]
    print("PRESENT records:", len(all_presents),
          "distinct (mapped base, staging, pitch):", len({row.groups()[3:6] for row in all_presents}))
    print("Staging/pitch counts:", Counter(row.groups()[4:6] for row in all_presents))
    print("Strict wait/XR/converted/CPU mapping joins:", len(completes))
    print("Joined fingerprints (surface, XR, converted, mapped, late):",
          Counter(value for _, value in completes))
    sustain = list(swap_audit["PRESENT"].finditer(log))
    print("Last 106 sustain samples (converted, mapped, late):",
          Counter(row.groups()[3:5] + (row[7],) for row in sustain[-106:]))
    print("Home page offsets witnessed:", sorted(set(OFFSETS.findall(log)) & {
        "0.00", "414.00", "828.00", "1242.00"
    }))
    for call in swap_audit["CALL"].finditer(log):
        before = [(row[1], row[2]) for row, _ in completes if row.start() < call.start()]
        after = [(row[1], row[2]) for row, _ in completes if row.start() > call.start()]
        print(f"Call {call[1]} {call[2]}: surrounding complete swap IDs and microseconds", before[-1:], after[:1])
    print("Call audio activated:", bool(re.search(r"^LAPIS CALL: call \d+ answered, audio on$", log, re.M)))


if __name__ == "__main__":
    main()

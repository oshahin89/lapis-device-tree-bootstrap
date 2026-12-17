#!/usr/bin/env python3
"""Summarize the K437 supervisor, pixel oracle and defined Store observations."""

import argparse
from collections import Counter
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ui-k418-present-cache"))
from analyze import decode  # noqa: E402

MODES = (
    *(f"lod-{i:02d}" for i in range(12, 17)),
    "native-control", "rt2-bgra", "rt2-xr", "store-only",
    "live-draw", "live-blit", "mip-fetch", "mip-chain",
    *(f"lod-{i:02d}" for i in range(12)),
)
BEGIN = re.compile(r"\bLAPIS ISOLATED BEGIN --([\w-]+)\b")
END = re.compile(r"\bLAPIS ISOLATED (EXIT|SIGNAL|TIMEOUT|WAIT ERROR) --([\w-]+)(?: (-?\d+))?")
STEP = re.compile(r"\bLOD STEP case=(\d+) phase=(\d+) ([\w-]+)")
ORACLE = re.compile(r"\bLOD ORACLE case=(\d+) spatial_bad=(\d+) uniform_bad=(\d+) lanes=(\d+)")
PIXELS = re.compile(r"\bLOD PIXELS [\w-]+ first=(\w+) center=(\w+) last=(\w+) case=(\d+)")
STORE_CASE = re.compile(r"\bcase (BGRA8|XR10) A=Store (split|same-buffer)\b")
CONSUMER = re.compile(r"\b(MATCH|FAIL) consumer phase ([0-3])\b")


def summarize(log):
    starts = list(BEGIN.finditer(log))
    counts = Counter(m[1] for m in starts)
    windows = {
        m[1]: log[m.end():next_start.start() if next_start else len(log)]
        for m, next_start in zip(starts, [*starts[1:], None])
        if counts[m[1]] == 1
    }
    print("observed order matches K437:", tuple(m[1] for m in starts) == MODES)
    for mode in MODES:
        if mode not in windows:
            print(mode, "missing start" if not counts[mode] else "duplicate starts")
            continue

        window = windows[mode]
        ends = [(m[1], m[3]) for m in END.finditer(window) if m[2] == mode]
        status = ", ".join(" ".join(filter(None, event)) for event in ends)
        print(mode, status or "no terminal status")
        if mode.startswith("lod-"):
            case = int(mode[4:])
            steps = [(int(m[2]), m[3]) for m in STEP.finditer(window) if int(m[1]) == case]
            for phase, label in steps[-1:]:
                print(f"  last checkpoint {phase} {label}")
            for m in PIXELS.finditer(window):
                if int(m[4]) == case:
                    print(f"  first/center/last {m[1]}/{m[2]}/{m[3]}")
            oracle = [m for m in ORACLE.finditer(window) if int(m[1]) == case]
            if len(oracle) == 1:
                m = oracle[0]
                print(f"  spatial_bad={m[2]} uniform_bad={m[3]} lanes={m[4]}")
            else:
                print("  no unique pixel oracle")
            if "LOD FAULT sig=" in window:
                print("  fault context present in private capture")
        elif mode == "store-only":
            # The following case header, including DontCare, ends a Store case.
            for case_window in re.split(r"(?=\bcase (?:BGRA8|XR10) A=)", window):
                case = STORE_CASE.match(case_window)
                if case:
                    results = ", ".join(f"{m[2]}:{m[1]}" for m in CONSUMER.finditer(case_window))
                    print(f"  {case[1]} Store {case[2]} {results or 'no samples'}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    args = parser.parse_args()
    log, wrapped, flushes = decode(args.capture)
    print(f"wrapped={wrapped} flushes={flushes}")
    summarize(log)


if __name__ == "__main__":
    main()

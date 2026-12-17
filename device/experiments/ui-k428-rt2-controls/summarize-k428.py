#!/usr/bin/env python3
"""Emit bounded process/pixel results from a private K428 SWEETLOG."""
import argparse
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "ui-k418-present-cache"))
from analyze import decode

MODES = ("native-control", "rt2-bgra", "rt2-xr", "store-only", "live-draw", "live-blit")
EVENTS = re.compile(r"LAPIS ISOLATED (BEGIN|EXIT|SIGNAL|TIMEOUT|WAIT ERROR) --([\w-]+)(?: (-?\d+))?")


def parse(log):
    matches = list(EVENTS.finditer(log))
    out = {key: {"starts": 0, "ends": [], "records": []} for key in MODES}
    for i, m in enumerate(matches):
        event, key, value = m.groups()
        if key not in out:
            continue
        entry = out[key]
        if event != "BEGIN":
            entry["ends"].append((event, int(value) if value is not None else None))
            continue
        entry["starts"] += 1
        end = matches[i+1].start() if i+1 < len(matches) else len(log)
        chunk = log[m.end():end]
        for pattern in (
            r"CONTROL native (?:BGRA8|XR10) (?:PASS|FAIL|setup (?:OK|FAIL))",
            r"RT2 (?:BGRA8|XR10) (?:setup (?:OK|FAIL)|phase \d+ independent-mask (?:PASS|FAIL) same-pass-fetch (?:PASS|FAIL))",
            r"(?:FAIL RT2 fetch|FAIL consumer-after-cache-invalidate) phase \d+ pixel \d+,\d+ channel \d+ actual [0-9a-fx]+ expected [0-9a-fx]+",
            r"MATCH native-copy-(?:first-read|other-surface-preserved) phase \d+",
            r"CHECKPOINT live (?:draw|blit) (?:start stride \d+ alignment \d+|buffer mapping|input created|pipeline returned|phase \d+ (?:encoding|encoded|CPU write complete|GPU complete|read returned))",
            r"MATCH buffer input (?:draw|blit) (?:nonzero control|late CPU write)",
        ):
            entry["records"].extend(re.findall(pattern, chunk))
        entry["store_matches"] = len(re.findall(r"MATCH consumer phase [0-3](?! \()", chunk))
    return out


def self_test():
    log = ("LAPIS ISOLATED BEGIN --rt2-xr\nRT2 XR10 phase 0 independent-mask FAIL same-pass-fetch FAIL\n"
           "LAPIS ISOLATED EXIT --rt2-xr 1\nLAPIS ISOLATED BEGIN --live-draw\n"
           "CHECKPOINT live draw phase 0 encoding\nLAPIS ISOLATED TIMEOUT --live-draw\nLAPIS ISOLATED SIGNAL --live-draw 9\n"
           "LAPIS ISOLATED BEGIN --live-blit\nMATCH buffer input blit nonzero control\nLAPIS ISOLATED EXIT --live-blit 0")
    a = parse(log)
    assert a["rt2-xr"]["ends"] == [("EXIT", 1)] and "independent-mask FAIL" in a["rt2-xr"]["records"][0]
    assert a["live-draw"]["ends"] == [("TIMEOUT", None), ("SIGNAL", 9)]
    assert a["live-draw"]["records"] == ["CHECKPOINT live draw phase 0 encoding"]
    assert a["live-blit"]["ends"] == [("EXIT", 0)]
    assert not a["store-only"]["starts"]


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--self-test", action="store_true")
    p.add_argument("capture", type=Path, nargs="?")
    args = p.parse_args()
    if args.self_test:
        self_test()
        print("PASS K428 classification: outcomes, timeouts, signal, checkpoint, missing case")
    if args.capture:
        s, wrapped, flushes = decode(args.capture)
        print("wrapped", wrapped, "flushes", flushes)
        for mode, result in parse(s).items():
            print(mode, "starts", result["starts"], "ends", result["ends"], "Store matches", result.get("store_matches", 0))
            print("\n".join("  "+line for line in result["records"]))

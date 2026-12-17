#!/usr/bin/env python3
"""Verify the K440 controls and report only established live trace joins."""
import argparse
from collections import Counter, defaultdict
import hashlib
from pathlib import Path
import re
from runpy import run_path

experiments = Path(__file__).resolve().parents[1]
retained = run_path(str(experiments / "ui-k439-display/read-retained.py"))["decode"]
present = run_path(str(experiments / "ui-k440-fetch/audit-presentation.py"))
audit = present["audit"]
blur = run_path(str(experiments.parent / "research/idroid/audit-blur-trace.py"))["audit"]
INPUT = re.compile(r"^content input op (\d+) c (\d+) binding (\d+) tex \S+ resource (\S+) sid \d+ same_target (\w+)$", re.M)
TARGET = re.compile(r"^content target op (\d+) c (\d+) index (\d+) tex \S+ resource (\S+) sid \d+ fmt \d+ size \d+x\d+ level (\d+)$", re.M)
EXIT = re.compile(r"mode=(--[a-z0-9-]+) spawn=0 wait=1 status=(0|256) timeout=0 sec=(\d+)")
PHASE = re.compile(r"^MIP CASE aliased=(\d+) split=(\d+)$", re.M)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def capture(path, expected, payload, flushes):
    data = path.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    require(digest == expected, f"Unexpected capture SHA-256 for {path.name}")
    total, flush, rows = retained(data)
    require((total, flush) == (payload, flushes), f"Unexpected SWEETLOG header for {path.name}")
    log, wrapped, ring_flush = audit["decode"](path)
    require(not wrapped and ring_flush == flush, "Expected complete unwrapped K440 payload")
    print(f"{path.name} SHA-256 {digest} bytes={len(data)} payload={total} flushes={flush}")
    print("Allocator snapshot", rows[27])
    return rows, log


def analyze_fetch(path):
    rows, log = capture(path, "9bb9eac9d553c024eb5fe591fe66a5cd334678c97a25254aa1acc46dcde21ec8", 3186661, 412)
    modes = [f"--lod-{n}" for n in range(17, 25)] + [
        "--mip-fetch", "--mip-fetch-near", "--mip-chain", "--mip-chain-near",
        "--lod-09", "--lod-10", "--lod-11", "--lod-12", "--lod-16", "--native-control", "--store-only",
    ]
    expected_fail = {"--lod-17", "--lod-19", "--lod-21", "--lod-23", "--mip-fetch", "--mip-chain"}
    for i, mode in enumerate(modes):
        match = EXIT.fullmatch(rows[8+i])
        require(match and match[1] == mode and (int(match[2]) == 256) == (mode in expected_fail), f"Unexpected exit for {mode}")
    for i in range(8):
        word = "3400" if i & 1 else "3000"
        bad = "0/0" if i & 1 else "1024/1024"
        expected = f"mip={17+i} tex={i//4} samp=0 clamp=0/{i&2} near={i&1} lod=1 px={word}/{word}/{word} bad={bad}"
        require(rows[i] == expected, f"Unexpected matrix row {i}")
    for mode, mask in (("--mip-fetch", "1"), ("--mip-fetch-near", "7")):
        child = log.split("LAPIS ISOLATED BEGIN " + mode + "\n", 1)[1].split("LAPIS ISOLATED EXIT", 1)[0]
        require(re.findall(r"(?m)^MIP FETCH requested=(\d+)$", child) == ["0", "1", "2"], "Missing fetch levels")
        require(re.search(rf"(?m)^K440 FETCH near=[01] lod0-2-pass-mask={mask}$", child), "Unexpected raw fetch mask")
        require(child.count("MIP PASS stage=fetch level=") == int(mask, 16).bit_count(), "Fetch mask differs from raw pixel records")
    require(rows[29].endswith("-mask=0") and rows[30] == "fetch near=1 lod0-2-pass-mask=7" and rows[31].endswith("-mask=f"), "Bad fixed masks")
    for mode in ("--mip-chain", "--mip-chain-near"):
        child = log.split("LAPIS ISOLATED BEGIN " + mode + "\n", 1)[1].split("LAPIS ISOLATED EXIT", 1)[0]
        phases = list(PHASE.finditer(child))
        require([p.groups() for p in phases] == [("0", "1"), ("0", "0"), ("1", "1"), ("1", "0")], "Incomplete mip-chain matrix")
        for i, phase in enumerate(phases):
            body = child[phase.end():phases[i+1].start() if i + 1 < len(phases) else len(child)]
            require("stage=sample-2" in body, "Missing chain pixel oracle")
            require(("MIP FAIL" not in body) == mode.endswith("-near"), "Unexpected chain phase result")
    print("PASS raw and retained fetch masks 1/7 and chain masks 0/f, eight matrix rows and 19 child exits")
    names, alias_hints, levels, _ = blur(log)
    print("Named live passes", dict(names), "object-only alias hints", dict(alias_hints), "destination level counts", dict(levels))
    targets = defaultdict(list)
    for op, commit, slot, resource, level in TARGET.findall(log):
        targets[commit, op, resource].append((slot, level))
    joins = Counter()
    for op, commit, binding, resource, alias in INPUT.findall(log):
        if int(alias, 16) and resource not in ("0x0", "(nil)"):
            for slot, level in targets[commit, op, resource]:
                if int(alias, 16) & 1 << int(slot):
                    joins[level] += 1
    print("Exact same-op resource joins by destination mip", dict(joins), "(sampled mip/layer unavailable)")
    print("SBIconScrollView records", log.count("view SBIconScrollView"))


def analyze_presentation(path):
    rows, log = capture(path, "abab5c285e6e596088c397ffb9b159e506e807069c5bb7dfe87e3df6dde500cb", 2446689, 406)
    samples = list(audit["PRESENT"].finditer(log))
    for phase, count in enumerate((5, 2, 1, 2)):
        match = present["PHASE"].fullmatch(rows[phase])
        require(match is not None, f"Missing pattern phase {phase}")
        expected = present["expected_tag"](int(match[2]))
        sid, first, last = map(int, match.groups()[2:])
        joined = [(m[4], m[5], m[6], m[7]) for m in samples if int(m[3]) == sid and first <= int(m[1]) <= last]
        require(joined == [(expected, expected, "1", "0")] * count, f"Pattern mismatch in phase {phase}")
        print(f"Phase {phase}, SID {sid}, swaps {first}-{last}, {count} source/mapped matches {expected}")
    require("SBIconScrollView" not in log, "Unexpected Home Screen scroll witness")
    print("PASS ten calibrated samples; no SBIconScrollView records")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fetch", type=Path)
    parser.add_argument("presentation", type=Path)
    args = parser.parse_args()
    analyze_fetch(args.fetch)
    analyze_presentation(args.presentation)

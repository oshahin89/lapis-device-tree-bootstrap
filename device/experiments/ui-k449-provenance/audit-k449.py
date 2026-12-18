#!/usr/bin/env python3
"""Independently verify the three K449 captures, without exporting private payloads."""
import argparse
from collections import Counter
import hashlib
import math
from pathlib import Path
import re
from runpy import run_path
import struct

BASE = Path(__file__).resolve().parents[1]
reader = run_path(str(BASE / "ui-k439-display/audit-k438.py"))
retained = run_path(str(BASE / "ui-k439-display/read-retained.py"))["decode"]
blobs = run_path(str(BASE / "ui-k446-xr-producer/extract-blobs.py"))["parse"]
maps = run_path(str(BASE / "ui-k448-nonfinite/read-maps.py"))["parse"]
EXPECTED = {
    "Late": ("7040633a83898768f2724b949814a28d3dbbb8dbfb9da7a38349225887e33c1a",
             4655538, 405, 723, 81, 60),
    "Active": ("9ebddc0ba2b2c956d32cfd390478ebe89ae5e90265003470664c448ded9925c6",
               5158470, 403, 739, 83, 57),
    "Allocator": ("d26e3287658ee9860a48638f398abf97d57fc4755850a530c175077eddb53041",
                  3489376, 420, 0, 50, 47),
}
ORDER = (16, 17, 18, 1, 6, 5, 14, 0, 8, 13, 15, 19, 20, 21, 22, 2, 9, 4, 7)
OLD = (0x3000,) * 4
INPUT = (
    (0x7c00, 0x3800, 0x3400, 0x3c00),
    (0x3400, 0x3800, 0x3a00, 0x7e00),
    (0x7800, 0x7800, 0x3400, 0x3c00),
    (0x3400, 0x3800, 0x3a00, 0x3c00),
    (0xfc00, 0x3800, 0x3400, 0x3c00),
    (0x3400, 0x3800, 0x3a00, 0x7c00),
)


def half(word):
    return struct.unpack("<e", struct.pack("<H", word))[0]


def round_half(value):
    try:
        return half(struct.unpack("<H", struct.pack("<e", value))[0])
    except OverflowError:
        return math.copysign(math.inf, value)


def oracle(case, x):
    """Recompute Isrc's half-rounded x+y+w+z and exponent sanitizer."""
    q = {2: 0, 4: 2, 5: 3, 6: 4, 7: 5, 20: 4, 21: 3, 22: 3}.get(
        case, (x // 48 + (case == 8)) % 4)
    words = INPUT[q]
    if case == 9:
        return words
    if case in (14, 22):
        return (0, 0, 0, 0x3c00)
    r, g, b, a = map(half, words)
    total = round_half(round_half(round_half(r + g) + a) + b)
    if not math.isfinite(total):
        return (0, 0, 0, words[3] if math.isfinite(a) else 0x3c00)
    return words


def equal(actual, expected):
    return actual == expected or (math.isnan(half(actual)) and math.isnan(half(expected)))


def audit_maps(log, slots, records):
    map_records, valid = maps(log)
    assert len(map_records) == len(valid) == 38
    exits = re.findall(r"K449 EXIT run=(\d+) case=(\d+) spawn=(\d+) wait=(\d+) status=(\d+) timeout=(\d+)", log)
    assert len(exits) == len(ORDER)
    native_records = {tuple(r["key"]): r["data"] for r in records}
    for case in (0, 1, 2, 4, 6, 9, 16, 17, 18):
        address = re.search(rf"K446 NATIVE c=\d+ op={case} vs=(\w+) fs=(\w+) .*?scissor=0,0-192,192 clear=(\w+) resolve=c draws=4", log)
        assert address and address[3] == ("c" if case == 16 else "8")
        digest = hashlib.sha256(native_records["ISA", address[2], f"op{case}-stage1"]).hexdigest()
        assert digest == ("cd064445666fcb0e9f5af439f835ba2dd7204d1d039d4b962ba84ee177aec915" if case == 9 else
                          "d8a00962efbb03959cd220337b1e60c97dad412388b4437358cc8cab7fe1438f")
        assert hashlib.sha256(native_records["ISA", address[1], f"op{case}-stage0"]).hexdigest() == "1461a53447fcd1ef0ee1ee58ef97e27617320fbc87be6a59ff3b50aa6ab35d8c"
    assert slots[7] == "pool reuse=1181 largest=505 free=33 high=519"
    pass_mask = 0
    for run, case in enumerate(ORDER):
        mask, pixels = valid[case, "mask"], valid[case, "pixels"]
        sentinel = (0x3600,) * 4 if case == 16 else OLD
        counts = Counter()
        bad_grid = bytearray()
        for i, pixel in enumerate(struct.iter_unpack("<4H", pixels)):
            want = oracle(case, i % 192)
            mismatch = sum(1 << k for k in range(4) if not equal(pixel[k], want[k]))
            nf = sum((v & 0x7c00) == 0x7c00 for v in pixel)
            flags = mismatch | (16 if pixel == sentinel else 0) | (32 if pixel == OLD else 0) | (64 if nf else 0)
            assert flags == mask[i], (case, i, flags, mask[i])
            counts["bad"] += mismatch.bit_count()
            counts["change"] += pixel != sentinel
            counts["seed"] += pixel == sentinel
            counts["old"] += pixel == OLD
            counts["nf"] += nf
            if mismatch:
                assert pixel == OLD and mismatch == 15
            bad_grid.append(bool(mismatch))
        expected = re.fullmatch(r"nfcase=(\d+) bad=(\d+) change=(\d+) seed=(\d+) old=(\d+) nf=(\d+) lanes=(\d+)", slots[8 + run])
        assert expected and tuple(map(int, expected.groups())) == (
            case, *(counts[k] for k in ("bad", "change", "seed", "old", "nf")), 147456)
        assert tuple(map(int, exits[run])) == (run, case, 0, 1, 256 if counts["bad"] else 0, 0)
        if not counts["bad"]:
            pass_mask |= 1 << run
        print("case", case, dict(counts))
        if counts["bad"]:
            x_edges = set()
            y_edges = set()
            runs = []
            last = None
            for y in range(192):
                row = bad_grid[y*192:(y+1)*192]
                edges = tuple(x for x in range(193)
                              if (row[x] if x < 192 else 0) != (row[x-1] if x else 0))
                x_edges.update(edges)
                if edges != last:
                    runs.append((y, edges))
                    y_edges.add(y)
                    last = edges
            mixed = {}
            for size in (4, 8, 16, 32, 64):
                mixed[size] = sum(0 < sum(sum(bad_grid[y*192+x:y*192+x+size])
                                            for y in range(yy, yy+size)) < size*size
                                  for yy in range(0, 192, size) for x in range(0, 192, size))
            print("  mismatch runs (start row, x edges)", runs)
            print("  mixed square tiles", mixed, "x edges aligned to 8", all(x % 8 == 0 for x in x_edges))
    assert pass_mask == 0x47ffe
    assert slots[27] == "groups create=22 destroy=21 retired=0 tail=505 recycled=33"
    assert 28 not in slots
    assert slots[29] == "K449 spawn=000 wait=7ffff time=000 signal=000 init=000 setup=000"
    assert slots[30] == "K449 done=7ffff pass=47ffe"
    print("PASS independent half oracle, all 2,801,664 lanes and mask flags")


def geometry(log, records):
    """Exact captured axis-aligned quad reconstruction, clipped at pixel centers."""
    payloads = {tuple(r["key"]): r["data"] for r in records}
    command = 165249276
    stats = {}
    for m in re.finditer(rf"K448 ACTIVE c={command} op=(\d+) role=(\S+) .*? n=(\d+) nf_lanes=(\d+) nf_pixels=(\d+) nf_alpha=(\d+) zero_rgb=(\d+) alpha0=(\d+) raw_min=(\d+) raw_max=(\d+) errors=(\d+)", log):
        stats[int(m[1]),m[2]] = tuple(map(int,m.groups()[2:]))
    assert stats[28,"early-input"] == (8694,0,0,0,0,0,75,441,0)
    assert stats[28,"late-target-before"] == stats[28,"late-output"] == (8827,0,0,0,8827,8827,0,0,0)
    assert stats[38,"early-input"] == stats[39,"early-input"] == stats[28,"early-input"]
    assert stats[40,"late-output"] == (40960,0,0,0,40960,40960,0,0,0)
    assert (38,"late-output") not in stats and (39,"late-output") not in stats and (40,"early-input") not in stats
    for op in (28, 38, 39, 40):
        def buf(name):
            return payloads["BUF", f"{command:x}", f"op{op}-{name}"]
        state = re.search(rf"K448 STATE c={command} op={op} .*?scissor=0,0,(\d+),(\d+) viewport=0,0,(\d+),(\d+)", log)
        assert state
        sw, sh, w, h = map(int, state.groups())
        index = [v[0] for v in struct.iter_unpack("<H", buf("indices"))]
        assert len(index) % 6 == 0 and max(index)*48+40 <= len(buf("s0-b1"))
        matrix = struct.unpack_from("<16f", buf("s0-b2"))
        transform = struct.unpack_from("<4f", buf("s0-b3"))
        vertices = {}
        for i in set(index):
            position = struct.unpack_from("<4f", buf("s0-b1"), i*48)
            uv = struct.unpack_from("<2f", buf("s0-b1"), i*48+16)
            clip = [sum(matrix[c*4+r]*position[c] for c in range(4)) for r in range(4)]
            assert clip[3] == 1 and clip[2] == 0
            vertices[i] = ((1+clip[0])*w/2, (1-clip[1])*h/2,
                           uv[0]*transform[0]+transform[2], uv[1]*transform[1]+transform[3])
        rows = [set() for _ in range(sh)]
        for start in range(0, len(index), 6):
            a,b,c,d,e,f = index[start:start+6]
            assert c == d and a == f
            A,B,C,E = (vertices[i] for i in (a,b,c,e))
            assert A[0] == E[0] and B[0] == C[0] and A[1] == B[1] and C[1] == E[1]
            x0,x1 = sorted((A[0],B[0]))
            y0,y1 = sorted((A[1],E[1]))
            # Half-open edges. Ignore subpixel floating error only near exact half-pixel boundaries.
            for y in range(max(0, math.ceil(y0-.5-1e-4)), min(sh, math.ceil(y1-.5-1e-4))):
                rows[y].update(range(max(0,math.ceil(x0-.5-1e-4)), min(sw,math.ceil(x1-.5-1e-4))))
        native = re.search(rf"K446 NATIVE c={command} op={op} vs=(\w+) fs=(\w+) .*", log)
        assert native
        for stage, address in enumerate(native.groups()):
            data = payloads["ISA", address, f"op{op}-stage{stage}"]
            print("op", op, "stage", stage, "ISA", hashlib.sha256(data).hexdigest())
        coverage = sum(map(len, rows))
        sample_rows = [i*(sh-1)//6 for i in range(7)]
        sampled_coverage = sum(len(rows[y]) for y in sample_rows)
        print("op", op, "indices", len(index), "max index", max(index), "coverage", coverage,
              "sampled covered", sampled_coverage, "bias", struct.unpack_from("<f",buf("s1-b2"))[0])
        if op == 28:
            assert coverage == 1242*2688 and sampled_coverage == 1242*5
            source_rows = {i*2687//6 for i in range(7)}
            assert not source_rows.intersection(y-1 for y in sample_rows if rows[y])
            print("op28 no measured source row corresponds to covered measured destination rows")
        if op == 40:
            assert coverage == 128*320
            print("op40 clamp UBO", struct.unpack_from("<4f",buf("s1-b1"),192))


def audit(name, path):
    digest, total, flushes, ops, blob_count, joins = EXPECTED[name]
    raw = path.read_bytes()
    assert hashlib.sha256(raw).hexdigest() == digest
    actual_total, actual_flushes, slots = retained(raw)
    assert (actual_total, actual_flushes) == (total, flushes)
    log, wrapped, actual_flushes = reader["decode"](path)
    assert wrapped == (total > 4194304) and actual_flushes == flushes
    print(name, len(raw), digest, total, flushes, "overwrite", max(0,total-4194304))
    records, valid = blobs(log)
    assert len(records) == len(valid) == blob_count
    plan = Counter(re.findall(r"K449 PLAN c=(\d+) op=(\d+)", log))
    execute = Counter(re.findall(r"K449 EXEC c=(\d+) op=(\d+)", log))
    assert plan == execute and len(plan) == ops
    if ops:
        assert set(plan.values()) == {1}
        for slot in range(8,18):
            m = re.fullmatch(r"p=(\d+) s=(\d+) c=(\d+) w=(\d+) o=\d+ g=(\d+)/(\d+)/(\d+) t=(\w+)",slots[slot])
            assert m and m[3] == m[4] and m[5] == m[6] == m[7]
            print(slot, slots[slot])
    joined = list(reader["join"](log))
    assert len(joined) == joins
    print("joined", Counter(v for _,v in joined), "home", log.count("SBIconScrollView"))
    bl = [dict(re.findall(r"(\w+)=(-?\d+)",line)) for line in re.findall(r"K449 BL at=[^\n]+",log)]
    dcs = list(map(int,re.findall(r"backlight: lapis: raw (\d+) .*?taken",log)))
    print("brightness", len(bl), {k:(min(int(r[k]) for r in bl),max(int(r[k]) for r in bl)) for k in bl[0]} if bl else {},
          "DCS", len(dcs), (min(dcs),max(dcs)) if dcs else None)
    if name == "Allocator":
        audit_maps(log, slots, valid)
    elif name == "Active":
        geometry(log, valid)
    print("PASS", name)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    for name in EXPECTED:
        ap.add_argument(name.lower(), type=Path)
    args = ap.parse_args()
    for name in EXPECTED:
        audit(name, getattr(args,name.lower()))

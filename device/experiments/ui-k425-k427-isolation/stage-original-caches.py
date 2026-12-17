#!/usr/bin/env python3
"""Restore only known shader cache record groups into the newest var_store backup."""
import argparse
from contextlib import ExitStack
import hashlib
import importlib.util
import mmap
import os
from pathlib import Path
import struct
import zlib

spec = importlib.util.spec_from_file_location("stager", Path(__file__).with_name("stage-cold.py"))
stager = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stager)
ci = stager.ci


def ranges(body, entries):
    result = {}
    for start, end, family in entries:
        key = "lapis" if family in ("mesa", "nir") else family
        if key not in ("lapis", "hakios-native") or struct.unpack_from("<I", body, start)[0] in (3, 4):
            raise ValueError("unexpected cache group or link")
        if key in result:
            lo, last, count = result[key]
            if last != start:
                raise ValueError("noncontiguous cache subtree")
            result[key] = (lo, end, count+1)
        else:
            result[key] = (start, end, 1)
    return result


def emit(dst, sources):
    size, crc = 0, 0
    for src, start, stop in sources:
        for at in range(start, stop, 1 << 20):
            b = src[at:min(at + (1 << 20), stop)]
            dst.write(b)
            size += len(b)
            crc = zlib.crc32(b, crc)
    return size, crc


def noncache_hash(body, size, groups):
    digest = hashlib.sha256()
    at = 0
    for lo, hi, _ in sorted(groups.values()) + [(size, size, 0)]:
        for k in range(at, lo, 1 << 20):
            digest.update(body[k:min(k + (1 << 20), lo)])
        at = hi
    return digest.hexdigest()


def splice(dst, latest, orig, latest_regions, original_regions, size):
    if not latest_regions or set(latest_regions) != set(original_regions):
        raise ValueError("cache roots do not match")
    at = 0
    spans = []
    delta = 0
    for name, (lo, hi, entries) in sorted(latest_regions.items(), key=lambda pair: pair[1][0]):
        orig_lo, orig_hi, orig_n = original_regions[name]
        spans += [(latest, at, lo), (orig, orig_lo, orig_hi)]
        at = hi
        delta += orig_n - entries
    spans.append((latest, at, size))
    n, crc = emit(dst, spans)
    return n, crc, delta


def self_test():
    import io
    orig = b"prefGOODend"
    post = b"nextNEWCACHEmodem"
    out = io.BytesIO()
    assert splice(out, post, orig, {"lapis": (4, 12, 2)}, {"lapis": (4, 8, 1)}, len(post)) == (
        len(b"nextGOODmodem"), zlib.crc32(b"nextGOODmodem"), -1)
    assert out.getvalue() == b"nextGOODmodem"
    assert noncache_hash(out.getvalue(), 13, {"lapis": (4, 8, 1)}) == noncache_hash(post, len(post), {"lapis": (4, 12, 2)})
    try:
        splice(out, post, orig, {"lapis": (4, 12, 2)}, {}, len(post))
    except ValueError:
        pass
    else:
        raise AssertionError("missing cache root accepted")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--self-test", action="store_true")
    p.add_argument("--latest", type=Path)
    p.add_argument("--original", type=Path)
    p.add_argument("--inactive", type=Path)
    p.add_argument("--out", type=Path)
    a = p.parse_args()
    if a.self_test:
        self_test()
        print("PASS cache replacement preserves unrelated newest records")
    if not any((a.latest, a.original, a.inactive, a.out)):
        return
    if not all((a.latest, a.original, a.inactive, a.out)):
        p.error("all paths required")
    os.umask(0o077)
    with ExitStack() as stack:
        h, b, latest = stager.open_slot(stack, a.latest)
        _, old, original = stager.open_slot(stack, a.original)
        _, _, inactive = stager.open_slot(stack, a.inactive)
        if latest[0] == inactive[0] or latest[1] <= inactive[1] or latest[1] <= original[1]:
            raise ValueError("newest/inactive/original generations are not ordered")
        lt = ranges(b, latest[-1])
        ot = ranges(old, original[-1])
        magic, ver, _, gen, size, entries, timestamp, _, _ = ci.HEAD.unpack_from(h)
        f = stack.enter_context(a.out.with_suffix(".body").open("xb"))
        n, crc, delta = splice(f, b, old, lt, ot, size)
        f.write(bytes((-n) % ci.PAGE))
        f.flush()
        os.fsync(f.fileno())
        header = ci.HEAD.pack(magic, ver, inactive[0], gen+1, n, entries+delta, timestamp, crc, 0)
        header = header[:52] + struct.pack("<I", zlib.crc32(header)) + bytes(ci.PAGE-56)
        r = stack.enter_context(a.out.with_suffix(".body").open("rb"))
        candidate = stack.enter_context(mmap.mmap(r.fileno(), 0, access=mmap.ACCESS_READ))
        restored = ci.inventory(header, candidate)
        if restored[5] != original[5]:
            raise ValueError("original cache records do not match")
        if noncache_hash(candidate, n, ranges(candidate, restored[-1])) != noncache_hash(b, size, lt):
            raise ValueError("the rest of the newest archive changed")
        with a.out.with_suffix(".head").open("xb") as out:
            out.write(header)
            out.flush()
            os.fsync(out.fileno())
        print("Validated original cache records; non-cache records unchanged; staged generation", restored[1])


if __name__ == "__main__":
    main()

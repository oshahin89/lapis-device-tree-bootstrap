#!/usr/bin/env python3
"""Prepare an offline, cache-only copy of an RDWVAR slot; never opens a device."""
import argparse
from contextlib import ExitStack

import hashlib
import importlib.util
import mmap
import os
from pathlib import Path
import struct
import zlib

spec = importlib.util.spec_from_file_location("cache_inventory", Path(__file__).with_name("cache-inventory.py"))
ci = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ci)


def open_slot(stack, base):
    head = base.with_suffix(".head").read_bytes()
    f = stack.enter_context(base.with_suffix(".body").open("rb"))
    if not os.path.isfile(f.name):
        raise ValueError("slot backup must be a regular local file")
    body = stack.enter_context(mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ))
    return head, body, ci.inventory(head, body)


def selected(head, body, cached):
    n, entries = ci.HEAD.unpack_from(head)[4:6]
    # Restore directories and dirtimes; isolate payload files only.
    removals = []
    for start, end, _ in cached:
        k = struct.unpack_from("<I", body, start)[0]
        if k in (3, 4):
            raise ValueError("unvalidated cache link")
        if k == 2:
            removals.append((start, end))
    spans = []
    at = 0
    for start, end in removals:
        if start < at or end <= start or end > n:
            raise ValueError("bad cache entry bounds")
        spans.append((at, start))
        at = end
    spans.append((at, n))
    return n, entries - len(removals), removals, spans


def propose(warm_head, warm_body, cached, slot, gen, f):
    _, entries, removals, spans = selected(warm_head, warm_body, cached)
    if not removals:
        raise ValueError("no identified caches to isolate")
    n = 0
    crc = 0
    digest = hashlib.sha256()
    with memoryview(warm_body) as view:
        for l, r in spans:
            for at in range(l, r, 1 << 20):
                data = view[at:min(at + (1 << 20), r)]
                f.write(data)
                digest.update(data)
                crc = zlib.crc32(data, crc)
                n += len(data)
                data.release()
    f.write(bytes((-n) % ci.PAGE))
    seconds = ci.HEAD.unpack_from(warm_head)[6]
    hdr = ci.HEAD.pack(b"RDWVAR\0\0", 1, slot, gen, n, entries, seconds, crc, 0)
    return hdr[:52] + struct.pack("<I", zlib.crc32(hdr)) + bytes(ci.PAGE-56), digest.hexdigest(), len(removals)


def self_test():
    import io
    def entry(k, path, data):
        b = ci.ENTRY.pack(k, 0, 0, 0, 0, len(path), 0, 0, 0, len(data)) + path + data
        return b + bytes((-len(b)) % 8)
    root = entry(1, ci.NIR, b"")
    system = entry(2, b"mobile/Library/Preferences/untouched", b"original")
    cached = entry(2, ci.NIR+b"/warm.nir", b"original-cache")
    original = root+cached+system
    h = ci.HEAD.pack(b"RDWVAR\0\0", 1, 0, 40, len(original), 3, 23, zlib.crc32(original), 0)
    h = h[:52] + struct.pack("<I", zlib.crc32(h)) + bytes(ci.PAGE-56)
    original += bytes((-len(original)) % ci.PAGE)
    out = io.BytesIO()
    cold, sha, count = propose(h, original, ci.inventory(h, original)[-1], 1, 41, out)
    payload = out.getvalue()
    assert payload[:len(root+system)] == root+system and count == 1
    assert ci.inventory(cold, payload)[2] == {"nir": 0}
    assert ci.inventory(h, original)[2] == {"nir": 1}
    assert hashlib.sha256(root+system).hexdigest() == sha
    assert ci.HEAD.unpack_from(cold)[6] == 23


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--self-test", action="store_true")
    p.add_argument("--warm", type=Path)
    p.add_argument("--alternate", type=Path)
    p.add_argument("--out", type=Path)
    a = p.parse_args()
    if a.self_test:
        self_test()
        print("PASS cold archive ledger: retains unrelated records and original, isolates only shader files")
    if not any((a.warm, a.alternate, a.out)):
        return
    if not all((a.warm, a.alternate, a.out)):
        p.error("need warm, alternate and out")
    os.umask(0o077)
    with ExitStack() as stack:
        h, b, warm = open_slot(stack, a.warm)
        _, _, other = open_slot(stack, a.alternate)
        if warm[0] == other[0] or warm[1] <= other[1]:
            raise ValueError("warm baseline must be newer and in other physical slot")
        f = stack.enter_context(a.out.with_suffix(".body").open("xb"))
        header, digest, nremoved = propose(h, b, warm[-1], other[0], warm[1]+1, f)
        f.flush()
        os.fsync(f.fileno())
        # Independent on-disk readback against accepted source bytes.
        f2 = stack.enter_context(a.out.with_suffix(".body").open("rb"))
        output = stack.enter_context(mmap.mmap(f2.fileno(), 0, access=mmap.ACCESS_READ))
        st = ci.inventory(header, output)
        n = ci.HEAD.unpack_from(header)[4]
        with memoryview(output) as view:
            if hashlib.sha256(view[:n]).hexdigest() != digest or sum(st[2].values()):
                raise ValueError("cold output differs from allowlisted source bytes")
        with a.out.with_suffix(".head").open("xb") as hf:
            hf.write(header)
            hf.flush()
            os.fsync(hf.fileno())
        print("validated offline candidate: slot", st[0], "generation", st[1],
              "shader files omitted", nremoved, "unrelated bytes retained exactly")


if __name__ == "__main__":
    main()

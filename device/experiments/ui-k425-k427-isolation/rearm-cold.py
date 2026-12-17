#!/usr/bin/env python3
"""Re-envelope the same vetted cold payload for the next inactive slot."""
import argparse
from contextlib import ExitStack
import hashlib
import importlib.util
import os
from pathlib import Path
import struct
import zlib

_here = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("stager", _here / "stage-cold.py")
stager = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stager)
ci = stager.ci


def header_for(template, current, inactive):
    if len(inactive) != ci.PAGE:
        raise ValueError("inactive readback is not one whole page")
    magic, version, active, generation, *_ = current
    slot = 1 - active
    if magic != b"RDWVAR\0\0" or version != 1 or active not in (0, 1) or generation >= 2**64-1:
        raise ValueError("invalid active generation")
    if any(inactive):
        im, iv, islot, igeneration, *_ = ci.HEAD.unpack_from(inactive)
        if (im, iv, islot) != (magic, version, slot) or igeneration >= generation:
            raise ValueError("inactive slot is not empty or strictly older")
        if zlib.crc32(inactive[:52] + bytes(4)) != ci.HEAD.unpack_from(inactive)[-1]:
            raise ValueError("inactive slot is neither valid nor completely empty")
    _, _, _, _, size, entries, timestamp, crc, _ = template
    hdr = ci.HEAD.pack(magic, version, slot, generation+1, size, entries, timestamp, crc, 0)
    return hdr[:52] + struct.pack("<I", zlib.crc32(hdr)) + bytes(ci.PAGE-56)


def self_test():
    raw = ci.HEAD.pack(b"RDWVAR\0\0", 1, 0, 371, 128, 2, 90, 0x1234, 0)
    active = ci.HEAD.pack(b"RDWVAR\0\0", 1, 1, 372, 256, 4, 99, 0x8765, 0)
    out = header_for(ci.HEAD.unpack(raw), ci.HEAD.unpack(active), bytes(ci.PAGE))
    assert ci.HEAD.unpack_from(out)[2:8] == (0, 373, 128, 2, 90, 0x1234)
    assert ci.HEAD.unpack_from(out)[8] == zlib.crc32(out[:52] + bytes(4))
    for bad in (b"\0", b"X"+bytes(ci.PAGE-1), out):
        try:
            header_for(ci.HEAD.unpack(raw), ci.HEAD.unpack(active), bad)
        except ValueError:
            pass
        else:
            raise AssertionError("invalid inactive header accepted")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--self-test", action="store_true")
    p.add_argument("--template", type=Path)
    p.add_argument("--active", type=Path)
    p.add_argument("--inactive-header", type=Path)
    p.add_argument("--out-header", type=Path)
    a = p.parse_args()
    if a.self_test:
        self_test()
        print("PASS exact cold payload re-envelope and active/inactive generation guards")
    paths = (a.template, a.active, a.inactive_header, a.out_header)
    if not any(paths):
        return
    if not all(paths):
        p.error("all paths are required")
    os.umask(0o077)
    with ExitStack() as stack:
        template, body, vetted = stager.open_slot(stack, a.template)
        aheader, _, _ = stager.open_slot(stack, a.active)
        if sum(vetted[2].values()) or any(vetted[4][family, k] for family in vetted[5] for k in (3, 4)):
            raise ValueError("template contains a cache file or link")
        header = header_for(ci.HEAD.unpack_from(template), ci.HEAD.unpack_from(aheader), a.inactive_header.read_bytes())
        slot, gen, *_ = ci.inventory(header, body)
        with a.out_header.open("xb") as f:
            f.write(header)
            f.flush()
            os.fsync(f.fileno())
        print("exact cold payload SHA-256", hashlib.sha256(body).hexdigest(), "slot", slot, "generation", gen)


if __name__ == "__main__":
    main()

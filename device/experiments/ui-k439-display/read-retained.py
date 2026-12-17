#!/usr/bin/env python3
"""Read K439's fixed records from an ordinary LapisLab SWEETLOG capture."""

import argparse
import hashlib
from pathlib import Path
import struct

HEADER_BYTES = 4096
RING_BYTES = 4194304
RECORD_OFFSET = 64
RECORD_COUNT = 32
RECORD_BYTES = 120


def decode(data):
    if len(data) != HEADER_BYTES + RING_BYTES:
        raise ValueError("Unexpected SWEETLOG file size")
    magic, version, ring, total, flushes = struct.unpack_from("<8sIIQQ", data)
    if (magic, version, ring) != (b"SWEETLOG", 1, RING_BYTES):
        raise ValueError("Invalid SWEETLOG header")
    if data[32:40] != b"K439REC1":
        raise ValueError("No K439 summary marker")
    entries = {}
    for slot in range(RECORD_COUNT):
        start = RECORD_OFFSET + slot * RECORD_BYTES
        row = data[start:start + RECORD_BYTES]
        value, end, padding = row.partition(b"\0")
        if not end or any(padding) or any(byte < 32 or byte > 126 for byte in value):
            raise ValueError(f"Invalid K439 summary slot {slot:02d}")
        if value:
            entries[slot] = value.decode("ascii")
    return total, flushes, entries


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    args = parser.parse_args()
    data = args.capture.read_bytes()
    total, flushes, records = decode(data)
    print(f"sha256={hashlib.sha256(data).hexdigest()} payload={total} flushes={flushes}")
    for slot, value in records.items():
        print(f"{slot:02d} {value}")


if __name__ == "__main__":
    main()

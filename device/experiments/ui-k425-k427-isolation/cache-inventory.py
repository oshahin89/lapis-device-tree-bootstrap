#!/usr/bin/env python3
"""Read an already backed-up RDWVAR slot; only report approved cache families."""
import argparse
from collections import Counter
import hashlib
import mmap
from pathlib import Path
import struct
import zlib

HEAD = struct.Struct("<8sIIQQQQII")
ENTRY = struct.Struct("<8IqQ")
PAGE = 4096
NIR = b"mobile/Library/LapisShaders"
MESA = NIR + b"/mesa"
NATIVE = b"db/hakios-metal-cache"


def group(path):
    for prefix, family in ((MESA, "mesa"), (NIR, "nir"), (NATIVE, "hakios-native")):
        if path == prefix or path.startswith(prefix + b"/"):
            return family
    # /private/var/tmp is normally excluded from persistence. If a port
    # variant included a temporary Hakios cache, don't miss it.
    stem = path.split(b"/", 2)
    if len(stem) >= 2 and stem[0] == b"tmp" and (
        stem[1] == b"hakios-metal-cache" or
        (stem[1].startswith(b"hakios-metal-cache-") and stem[1][len(b"hakios-metal-cache-"):].isdigit())
    ):
        return "hakios-temporary"
    return None


def inventory(header, body, versions=None):
    magic, version, slot, gen, n, entries, _, crc, hcrc = HEAD.unpack_from(header)
    if (len(header) != PAGE or magic != b"RDWVAR\0\0" or version != 1 or slot not in (0, 1)
            or not 0 < n < 2**31 - PAGE or len(body) != (n + PAGE - 1) // PAGE * PAGE
            or zlib.crc32(header[:52] + bytes(4)) != hcrc):
        raise ValueError("unexpected slot header or backup length")
    with memoryview(body) as view:
        if zlib.crc32(view[:n]) != crc:
            raise ValueError("archive CRC mismatch")
        offsets = []
        counts, sizes, kinds = Counter(), Counter(), Counter()
        fingerprints = {}
        at = 0
        for _ in range(entries):
            start = at
            if at + ENTRY.size > n:
                raise ValueError("missing entry")
            kind, mode, uid, gid, flags, pathlen, nx, mtime_ns, mtime_s, size = ENTRY.unpack_from(view, at)
            at += ENTRY.size
            if kind not in range(1, 6) or not 0 < pathlen < 1024 or at + pathlen > n or nx > 4096:
                raise ValueError("invalid entry metadata")
            path = bytes(view[at:at+pathlen])
            if b"\0" in path or any(part in (b"", b".", b"..") for part in path.split(b"/")):
                raise ValueError("unsafe entry name")
            at += pathlen
            for _ in range(nx):
                if at + 8 > n:
                    raise ValueError("truncated xattr")
                a, b = struct.unpack_from("<II", view, at)
                if not 0 < a < 1024 or b > 256 << 10 or at + 8 + a + b > n:
                    raise ValueError("bad xattr")
                at += 8 + a + b
            if at + size > n or (kind in (1, 5) and size):
                raise ValueError("bad entry size")
            family = group(path)
            if kind == 4:
                target = bytes(view[at:at+size])
                if group(target) != family:
                    raise ValueError("hardlink crosses the allowed cache boundary")
            data_at = at
            at = (at + size + 7) & ~7
            if at > n:
                raise ValueError("bad entry padding")
            if family:
                if versions is not None and family == "nir" and kind == 2 and path.endswith(b".nir") and size >= 8:
                    magic, ver = struct.unpack_from("<II", view, data_at)
                    versions[ver if magic == 0x4C535043 else "unknown"] += 1
                counts[family] += kind == 2
                sizes[family] += size
                kinds[family, kind] += 1
                if family not in fingerprints:
                    fingerprints[family] = hashlib.sha256()
                fingerprints[family].update(view[start:at])
                offsets.append((start, at, family))
        if at != n:
            raise ValueError("entry count mismatch")
    return (slot, gen, counts, sizes, kinds, {k: v.hexdigest() for k, v in fingerprints.items()}, offsets)


def self_test():
    assert group(NIR + b"/shader.nir") == "nir"
    assert group(MESA + b"/mesa_shader_cache/foo") == "mesa"
    assert group(NATIVE + b"/old.stage") == "hakios-native"
    assert group(b"tmp/hakios-metal-cache-501/one.stage") == "hakios-temporary"
    assert not group(NIR + b"Unrelated/file")
    assert not group(b"mobile/Library/Caches/other")
    def pack(path, body, kind=2):
        chunk = ENTRY.pack(kind, 0, 0, 0, 0, len(path), 0, 0, 0, len(body)) + path + body
        return chunk + bytes((-len(chunk)) % 8)
    def slot(raw, entries):
        h = HEAD.pack(b"RDWVAR\0\0", 1, 0, 7, len(raw), entries, 0, zlib.crc32(raw), 0)
        return h[:52] + struct.pack("<I", zlib.crc32(h)) + bytes(PAGE-56), raw + bytes((-len(raw)) % PAGE)
    unrelated = pack(b"mobile/Library/State/file", b"unchanged")
    cache = pack(NIR + b"/s.nir", b"new-code")
    hdr, body = slot(unrelated + cache, 2)
    result = inventory(hdr, body)
    assert result[2] == {"nir": 1}
    assert result[-1] == [(len(unrelated), len(unrelated+cache), "nir")]
    for h, data in ((hdr, b"\0"+body[1:]), slot(unrelated + pack(MESA+b"/link", b"db/secret", 4), 2)):
        try:
            inventory(h, data)
        except ValueError:
            pass
        else:
            raise AssertionError("corrupt/cross-link archive accepted")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("base", nargs="*", type=Path, help="backup basename without .head/.body")
    args = ap.parse_args()
    if args.self_test:
        self_test()
        print("archive scope, CRC, offsets and cross-link checks pass")
    for base in args.base:
        versions = Counter()
        with base.with_suffix(".body").open("rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as b:
            slot, gen, count, size, kinds, tags, _ = inventory(base.with_suffix(".head").read_bytes(), b, versions)
        print("slot", slot, "generation", gen, "serialized NIR versions", dict(versions))
        for name in sorted(tags):
            print(name, "files", count[name], "bytes", size[name], "hash", tags[name][:16],
                  "links", kinds[name, 3] + kinds[name, 4])

#!/usr/bin/env python3
"""Rebuild the camera frame iOS (lapis_camera.c, k192+) prints into the sweetlog as "LAPIS IMG" lines.

usage: lapis_cam_frame.py kNN_sweetlog.bin OUTDIR

Part A: the whole grab window binned 8x (the 2x2 Bayer cell of each 8x8 block), part B: the centre 1:1;
parts C-F (k194): the exposure sweep, binned as A.
Writes, per part: a grey image of the raw values and one half-size colour image for each Bayer order (the main
camera, 4080x3060 S5KHPE, is GBRG per Android's colorFilterArrangement), stretched between the 1st and 99.5th percentile with a 2.2 gamma; and *_grey_fixed.png on one fixed scale (black level 1024 to full scale) so exposures
compare. Pure Python (zlib PNG).
"""
import base64
import re
import struct
import sys
import zlib
from pathlib import Path


def newest_boot_text(blob: bytes) -> str:
    pos = int.from_bytes(blob[16:24], "little")
    return blob[0x1000:0x1000 + pos].decode("latin1")


def parts(text: str):
    found = {}
    for m in re.finditer(r"LAPIS IMG ([A-Z]) begin (\d+) (\d+) bits (\d+) bytes (\d+)", text):
        found[m.group(1)] = dict(start=m.start(), w=int(m.group(2)), h=int(m.group(3)), bits=int(m.group(4)),
                                 size=int(m.group(5)), lines={})
    for p, info in found.items():
        for m in re.finditer(r"LAPIS IMG %s (\d+) ([A-Za-z0-9+/=]+)" % p, text[info["start"]:]):
            info["lines"].setdefault(int(m.group(1)), m.group(2))
    return found


def png(path: Path, w: int, h: int, rows, channels: int):
    raw = b"".join(b"\0" + bytes(r) for r in rows)
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2 if channels == 3 else 0,
                     0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def stretcher(values):
    s = sorted(values)
    lo, hi = s[len(s) // 100], s[min(len(s) - 1, len(s) * 995 // 1000)]
    span = max(hi - lo, 1)
    return lambda v: int(255 * min(max((v - lo) / span, 0.0), 1.0) ** (1 / 2.2))


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    text = newest_boot_text(Path(sys.argv[1]).read_bytes())
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    found = parts(text)
    if not found:
        sys.exit("no LAPIS IMG lines in the newest boot")
    for p, info in sorted(found.items()):
        w, h = info["w"], info["h"]
        n = max(info["lines"]) + 1 if info["lines"] else 0
        missing = [i for i in range(n) if i not in info["lines"]]
        data = b"".join(base64.b64decode(info["lines"].get(i, "")) for i in range(n))
        if missing or len(data) != info["size"]:
            print(f"part {p}: {len(missing)} lines missing, {len(data)} of {info['size']} bytes")
            data = data.ljust(info["size"], b"\0")[:info["size"]]
        v = list(struct.unpack(f"<{w * h}H", data))
        px = lambda x, y: v[y * w + x]
        print(f"part {p}: {w}x{h} {info['bits']}-bit, min {min(v)} max {max(v)} mean {sum(v) / len(v):.1f}")
        st = stretcher(v)
        png(out / f"part{p}_grey.png", w, h, ([st(px(x, y)) for x in range(w)] for y in range(h)), 1)
        full = (1 << info["bits"]) - 1
        fixed = lambda q: int(255 * min(max((q - 1024) / (full - 1024), 0.0), 1.0) ** (1 / 2.2))   # black 1024
        png(out / f"part{p}_grey_fixed.png", w, h, ([fixed(px(x, y)) for x in range(w)] for y in range(h)), 1)
        for order in ("RGGB", "BGGR", "GRBG", "GBRG"):
            pos = {}
            for i, c in enumerate(order):
                pos.setdefault(c, []).append((i & 1, i >> 1))
            cells = [[[sum(px(2 * cx + dx, 2 * cy + dy) for dx, dy in pos[c]) / len(pos[c]) for c in "RGB"]
                      for cx in range(w // 2)] for cy in range(h // 2)]
            mean = [sum(c[k] for row in cells for c in row) / (w * h / 4) for k in range(3)]
            gain = [mean[1] / max(m, 1e-9) for m in mean]       # grey-world white balance
            flat = [c[k] * gain[k] for row in cells for c in row for k in range(3)]
            st3 = stretcher(flat)
            png(out / f"part{p}_{order}.png", w // 2, h // 2,
                ([st3(c[k] * gain[k]) for c in row for k in range(3)] for row in cells), 3)
    print(f"written to {out}")


if __name__ == "__main__":
    main()

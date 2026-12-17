#!/usr/bin/env python3
"""Independent mathematical oracle; not a Vulkan, Metal, or iDroid execution."""
from fractions import Fraction as F
from itertools import product
from math import floor
import struct

SIZES = (64, 32, 16)
VALUES = (F(1, 8), F(1, 4), F(1, 2))
SITES = ((0, 0), (8, 8), (15, 15))


def half_bits(value):
    return struct.unpack("<H", struct.pack("<e", float(value)))[0]


def fetch(level, first_view_level=0, view_levels=3):
    assert 0 <= level < view_levels and first_view_level + view_levels <= len(VALUES)
    return VALUES[first_view_level + level]


def bilinear_zero(level, u, v):
    n = SIZES[level]
    xy = tuple(t * n - F(1, 2) for t in (u, v))
    x0, y0 = map(floor, xy)
    dx, dy = xy[0] - x0, xy[1] - y0
    total = F(0)
    for ox, oy in product(range(2), repeat=2):
        if 0 <= x0 + ox < n and 0 <= y0 + oy < n:
            total += VALUES[level] * (dx if ox else 1 - dx) * (dy if oy else 1 - dy)
    return total


def sample(lod, x, y, *, centered, linear_mip=False):
    center = F(1, 2) if centered else 0
    u, v = (x + center) / F(16), (y + center) / F(16)
    if not linear_mip:
        return bilinear_zero(floor(lod + F(1, 2)), u, v)
    lo = floor(lod)
    fraction = lod - lo
    return (1 - fraction) * bilinear_zero(lo, u, v) + fraction * bilinear_zero(lo + 1, u, v)


def self_test():
    assert [half_bits(fetch(lod)) for lod in range(3)] == [0x3000, 0x3400, 0x3800]
    assert [half_bits(fetch(lod, 1, 2)) for lod in range(2)] == [0x3400, 0x3800]
    for lod, linear, expected in [(0, False, 0x3000), (1, False, 0x3400), (2, False, 0x3800), (F(3, 2), True, 0x3600)]:
        for x, y in product(range(16), repeat=2):
            ideal = expected
            corner = expected - 0x400 * ((x == 0) + (y == 0))
            assert half_bits(sample(lod, x, y, centered=True, linear_mip=linear)) == ideal
            assert half_bits(sample(lod, x, y, centered=False, linear_mip=linear)) == corner


if __name__ == "__main__":
    self_test()
    print("all 16x16 reference pixels per case passed; no graphics API was run")
    for lod, linear in [(0, False), (1, False), (2, False), (F(3, 2), True)]:
        for centered in (False, True):
            bits = [half_bits(sample(lod, x, y, centered=centered, linear_mip=linear)) for x, y in SITES]
            name = "centered" if centered else "original"
            print(name, "LOD", lod, "first/center/last:", "/".join(f"{b:04x}" for b in bits))

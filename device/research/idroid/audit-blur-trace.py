#!/usr/bin/env python3
"""Read-only trace coverage audit; object equality is not subresource identity."""
import argparse
from collections import Counter
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "experiments/ui-k418-present-cache"))
from analyze import decode  # noqa: E402

OPS = re.compile(
    r"^lapis-metal:\s+op (\d+) kind \d+ \S+\+"
    r"(downsample_4_frag_lph|variable_blur(?:_clamp)?_downsample_frag_lph|glass_background_cr_lph)"
    r"\(\d+\): (\d+) submissions; into (\d+x\d+) fmt (\d+), "
    r"\d+ fs textures bound(, one of them its own target)?", re.M
)
RT = re.compile(r"\bcontent rt c \d+ batch \d+ index \d+ resource (?:0x[\da-fA-F]+|\(nil\)) level (\d+)")


def audit(log):
    passes = Counter()
    own = Counter()
    shapes = set()
    for _op, name, _submissions, dim, fmt, same in OPS.findall(log):
        passes[name] += 1
        own[name] += bool(same)
        shapes.add((name, dim, fmt))
    # These records expose destination level, not the sampled view or the
    # actual LOD taken. There is no safe join merely by dimensions or proximity.
    levels = Counter(map(int, RT.findall(log)))
    return passes, own, levels, sorted(shapes)


def tests():
    s = ("lapis-metal:   op 76 kind 3 downsample_blur_vert_lph(32)+variable_blur_downsample_frag_lph(83): "
         "1 submissions; into 108x56 fmt 115, 1 fs textures bound, one of them its own target\n"
         "content rt c 123 batch 4 index 0 resource 0x1234 level 2\n"
         "content rt c 124 batch 5 index 0 resource 0x1234 level 0\n")
    passes, own, levels, shapes = audit(s)
    assert passes == own == {"variable_blur_downsample_frag_lph": 1}
    assert levels == {0: 1, 2: 1}
    assert shapes == [("variable_blur_downsample_frag_lph", "108x56", "115")]
    assert not audit(s.replace("op 76", "x 76"))[0]
    assert not audit("content done c 123 result 0 failed 0 fence 1")[2]


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("capture", type=Path, nargs="?")
    cli.add_argument("--self-test", action="store_true")
    args = cli.parse_args()
    if args.self_test:
        tests()
        print("Synthetic trace-coverage assertions passed.")
    if args.capture:
        body, wrapped, _ = decode(args.capture)
        counts, own, levels, shapes = audit(body)
        print("wrapped:", wrapped)
        print("named passes:", dict(sorted(counts.items())))
        print("object-only own-target hints:", dict(sorted(own.items())))
        print("destination RT level records (all passes, not joined):", dict(sorted(levels.items())))
        print("named shader/dimension/format combinations:", len(shapes))
        print("No subresource, actual sampled LOD, or pixel causality is inferred.")

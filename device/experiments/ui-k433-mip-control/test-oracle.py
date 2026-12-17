#!/usr/bin/env python3
"""Verify the exact half-word oracle distinguishes wrong input levels and lanes."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

out = Path(sys.argv[1])
source = (out / "lapis_content_test.m").read_text()
oracle = source[source.index("static uint16_t\nmip_lane("):source.index("static void\nmip_upload(")]
permutations = []
for lod in range(3):
    air = (out / f"mip_read{lod}.ll").read_text()
    assert f"%texture, <2 x i32> %pixel, i32 {lod})" in air
    rotation = re.search(r"%rotated = shufflevector .*<4 x i32> <([^>]+)>", air)
    assert rotation is not None
    permutations.append("{" + ", ".join(re.findall(r"i32 (\d+)", rotation[1])) + "}")

test = """
int main(void)
{
    const unsigned lane[3][4] = PERMUTATIONS;
    for (unsigned y = 0; y < 16; ++y)
        for (unsigned x = 0; x < 16; ++x)
            for (unsigned c = 0; c < 4; ++c) {
                for (unsigned lod = 0; lod < 3; ++lod) {
                    uint16_t expected = mip_lane(x, y, c, lod + 1, 1);
                    assert(expected == mip_lane(x, y, lane[lod][c], lod + 1, 0));
                    for (unsigned wrong = 0; wrong < 3; ++wrong)
                        if (wrong != lod)
                            assert(expected != mip_lane(x, y, lane[lod][c], wrong + 1, 0));
                    assert(mip_lane(x, y, c, 0, lod + 1) ==
                           mip_lane(x, y, lane[lod][c], 0, lod));
                    for (unsigned earlier = 0; earlier < lod; ++earlier)
                        assert(mip_lane(x, y, c, 0, lod + 1) !=
                               mip_lane(x, y, lane[lod][c], 0, earlier));
                    for (unsigned decoy = 1; decoy < 9; ++decoy)
                        assert(mip_lane(x, y, c, 0, lod + 1) !=
                               mip_lane(x, y, lane[lod][c], decoy, 0));
                }
            }
    return 0;
}
"""
with tempfile.TemporaryDirectory() as tmp:
    c = Path(tmp) / "oracle.c"
    exe = c.with_suffix("")
    c.write_text("#include <assert.h>\n#include <stdint.h>\n" + oracle +
                 test.replace("PERMUTATIONS", "{" + ", ".join(permutations) + "}"))
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print("PASS uploaded LOD controls, wrong-level decoys and per-pass lane rotation")

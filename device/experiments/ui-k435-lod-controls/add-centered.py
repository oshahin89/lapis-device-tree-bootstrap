"""Append matched A/B LOD fixtures; leave K435 names and original AIR untouched."""
from pathlib import Path
import re
import sys

out = Path(sys.argv[1])
p = out / "lapis_content_test.m"
source = p.read_text()
suffixes = ("const", "nearest", "linear")
for suffix in suffixes:
    old = "lod_filtered_" + suffix
    new = "lod_center_" + suffix
    ir = (out / (old + ".ll")).read_text().replace(old, new)
    coord = "  %coord = fmul <2 x float> %xy, <float 6.250000e-02, float 6.250000e-02>"
    assert ir.count(coord) == 1
    ir = ir.replace(coord,
        "  %xy_center = fadd <2 x float> %xy, <float 5.000000e-01, float 5.000000e-01>\n"
        + coord.replace("%xy,", "%xy_center,"))
    (out / (new + ".ll")).write_text(ir)
    for pattern in (r'^#include "' + old + r'_bc\.h"$',
                    r'^\s*\{ "' + old + r'", 1, [^\n]+,$'):
        source, count = re.subn(pattern, lambda m: m[0]+"\n"+m[0].replace(old,new), source, flags=re.M)
        assert count == 1, (pattern, count)
    pattern = r'\{@"' + old + r'",[^}]+\}'
    found = re.findall(pattern, source)
    assert len(found) == (3 if suffix == "nearest" else 1)
    # The old linear case is last, has a trailing comma, and is unique.
    if suffix == "const":
        insert = []
    insert += ["\t\t" + case.replace(old,new) + "," for case in found]
tail = '{@"lod_filtered_linear",0,false,true,false,1.5f,0x3600},'
assert source.count(tail) == 1
source = source.replace(tail, tail + "\n" + "\n".join(insert))
# Log an interior pixel without changing first-mismatch or all-lanes checks.
point = '[texture getBytes:pixels bytesPerRow:width * 8 fromRegion:MTLRegionMake2D(0,0,width,width) mipmapLevel:level];'
assert source.count(point) == 1
source = source.replace(point, point + """
\tif (width == 16 && strcmp(name, "cpu-upload") != 0)
\t\tprintf("LOD PIXELS %s first=%#x center=%#x last=%#x\\n", name,
\t\t    pixels[0], pixels[(8*width+8)*4], pixels[(width*width-1)*4]);""")
p.write_text(source)

#!/usr/bin/env python3
"""Create original 13-tap half-float fixtures matching observed binding slots."""
from pathlib import Path
import shutil
import sys

out = Path(sys.argv[1])
base = Path("artifacts/.gpu-k440-fetch.LmyPhf")
for shader in base.glob("*.ll"):
    shutil.copyfile(shader, out / shader.name)
for name, old in (("k442_blur_near", "lod_center_nearest"), ("k442_blur_linear", "lod_center_linear")):
    source = (base / (old + ".ll")).read_text().replace(old, name)
    source = source.replace("ptr addrspace(2) %ubo) {", "ptr addrspace(2) %ubo, ptr addrspace(2) %unused_sampler) {")
    source = source.replace("!5 = !{!6, !7, !8}", "!5 = !{!6, !7, !8, !9}")
    source = source.replace('!"air.texture", !"air.location_index", i32 0', '!"air.texture", !"air.location_index", i32 3')
    source = source.replace('!"air.buffer_size", i32 4, !"air.location_index", i32 0', '!"air.buffer_size", i32 4, !"air.location_index", i32 1')
    source = source.replace("texture2d<float, access::sample>", "texture2d<half, access::sample>")
    source += '!9 = !{i32 3, !"air.sampler", !"air.location_index", i32 0, i32 1, !"air.arg_type_name", !"sampler", !"air.arg_name", !"unused_sampler"}\n'
    # Original, deliberately uniform-friendly 13-tap filter. The shader
    # reads the same runtime source level at every tap. Half weights and
    # all four expected fixture values are exactly representable.
    source = source.replace("{ <4 x float>, i8 } @air.sample_texture_2d.v4f32", "{ <4 x half>, i8 } @air.sample_texture_2d.v4f16")
    start = source.index("  %v = call")
    end = source.index("\n}", start)
    original = source[start:source.index("\n", start)]
    lines = ["  %center = " + original.split(" = ",1)[1],
             "  %center_color = extractvalue { <4 x half>, i8 } %center, 0",
             "  %sum0 = fmul <4 x half> %center_color, <half 0xH4400, half 0xH4400, half 0xH4400, half 0xH4400>"]
    offsets = [(1,0),(-1,0),(0,1),(0,-1),(1,1),(1,-1),(-1,1),(-1,-1),(2,0),(-2,0),(0,2),(0,-2)]
    for i,(x,y) in enumerate(offsets,1):
        lines.extend([f"  %coord{i} = fadd <2 x float> %coord, <float {x/16:.8e}, float {y/16:.8e}>",
                      f"  %tap{i} = " + original.split(" = ",1)[1].replace("<2 x float> %coord,", f"<2 x float> %coord{i},"),
                      f"  %value{i} = extractvalue {{ <4 x half>, i8 }} %tap{i}, 0",
                      f"  %sum{i} = fadd <4 x half> %sum{i-1}, %value{i}"])
    lines += ["  %result = fmul <4 x half> %sum12, <half 0xH2C00, half 0xH2C00, half 0xH2C00, half 0xH2C00>",
              "  %out = fpext <4 x half> %result to <4 x float>", "  ret <4 x float> %out"]
    source = source[:start] + "\n".join(lines) + source[end:]
    (out / (name + ".ll")).write_text(source)
build = (base / "build-staged.sh").read_text().replace("mip_near2; do", "mip_near2 k442_blur_near k442_blur_linear; do")
build = build.replace("mip_read*|mip_near*|lod_*", "mip_read*|mip_near*|lod_*|k442_blur_*")
(out / "build-staged.sh").write_text(build)

#!/usr/bin/env python3
"""Compile and disassemble the exact K433 AIR on the native compiler."""
import re

from build import command, compile_lowering, here, host, mesa, out, run, source

native = mesa / "native"
tool = "src/panfrost/clc/panfrost_compile"
tool_obj = tool + ".p/pan_compile.c.o"
probe = out / "test-fetch.o"
args = command(native, tool, tool_obj)
run([probe if arg == tool_obj else str(probe) + ".d" if arg == tool_obj + ".d"
     else here / "test-fetch.c" if arg.endswith("/pan_compile.c") else arg
     for arg in args] + ["-I../mesa-26.3.1/src/compiler/air"], native)

patched = out / "native-pan_nir_lower_tex.o"
compile_lowering(native, out / source.name, patched)
args = command(native, tool, tool)
shaders = []
for lod in range(3):
    ir = here.parent / "ui-k433-mip-control" / f"mip_read{lod}.ll"
    shader = out / f"mip_read{lod}.bc"
    run([host / "usr/lib/llvm-20/bin/llvm-as", ir, "-o", shader], native)
    shaders.append(shader)
disassembly = {}
for variant, replacement in (("stock", []), ("staged", [patched])):
    exe = out / f"test-fetch-{variant}"
    run([a for arg in args for a in
         ([exe] if arg == tool else [probe, *replacement, "src/compiler/air/libair.a"]
          if arg == tool_obj else [arg])], native)
    for arch in (11, 12):
        for lod, shader in enumerate(shaders):
            result = run([exe, arch, shader], native, capture_output=True, text=True)
            (out / f"{variant}-v{arch}-lod{lod}.asm").write_text(result.stdout)
            disassembly[variant, arch, lod] = result.stdout

for arch, lod in ((11, 0), (12, 0), (12, 1), (12, 2)):
    assert disassembly["stock", arch, lod] == disassembly["staged", arch, lod]

for lod in (1, 2):
    handle = disassembly["stock", 11, lod]
    staged = disassembly["staged", 11, lod]
    word = lod << 24
    assert f"0x20001800, 0x{word:08x}" in handle
    assert f"0x20001800, 0x00000000" in staged
    old_op = next(line for line in handle.splitlines() if "TEX_FETCH." in line)
    new_op = next(line for line in staged.splitlines() if "TEX_FETCH." in line)
    assert ".texel_offset." not in old_op
    assert ".texel_offset." in new_op and "@r0:r1:r2" in new_op
    assert re.search(rf"r2, (?:0x0, #)?0x{word:x}$", staged, re.M)

print("PASS v11 LOD 1/2 move to TEX_FETCH staging; v11 LOD 0 and all v12 fixtures are identical")

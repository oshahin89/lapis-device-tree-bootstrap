#!/usr/bin/env python3
"""Compile Metal controls using the actual production Gallium index lowering."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

repo = Path.cwd()
out = Path(sys.argv[1]).resolve()
native = repo / "build/mesa26-linux/native"
host = Path(os.environ.get("MESA_HOST", Path.home() / ".local/opt/mesa-host"))
ninja = Path(os.environ.get("MESA_NINJA", Path.home() / ".local/opt/mesa-venv/bin/ninja"))
env = os.environ | {"LD_LIBRARY_PATH": f"{host}/usr/lib/x86_64-linux-gnu:{host}/usr/lib/llvm-20/lib"}
driver = "src/gallium/drivers/panfrost"
obj = f"{driver}/libpanfrost.a.p/pan_nir_lower_res_indices.c.o"
tool = "src/panfrost/clc/panfrost_compile"
tool_obj = tool + ".p/pan_compile.c.o"
base = repo / "artifacts/.gpu-k440-fetch.LmyPhf"
k438 = repo / "artifacts/.gpu-k438-sampler-matrix.jRejVi"


def run(args, **kwargs):
    return subprocess.run(args, cwd=native, env=env, check=True, **kwargs)


def cmd(target, output):
    commands = run([ninja, "-t", "commands", target], capture_output=True, text=True)
    for line in reversed(commands.stdout.splitlines()):
        args = shlex.split(line)
        if "-o" in args and args[args.index("-o") + 1] == output:
            return args
    raise ValueError(output)


def compile_obj(target, oldobj, oldsource, source, dest, extra=()):
    run([dest if arg == oldobj else str(dest) + ".d" if arg == oldobj + ".d"
         else source if arg.endswith("/" + oldsource) else arg
         for arg in cmd(target, oldobj)] + list(extra))


harness = '#include "pan_context.h"\n' + (k438 / "compile-lod.c").read_text()
start = harness.index("static bool\nbind_fetch")
end = harness.index("\nint\nmain", start)
harness = harness[:start] + """bool panfrost_nir_lower_res_indices(nir_shader *, unsigned);

static void
verify_handle(unsigned arch, nir_texop op, enum glsl_sampler_dim dim,
              unsigned expected_table, unsigned expected_index)
{
   nir_builder b = nir_builder_init_simple_shader(MESA_SHADER_FRAGMENT, NULL, "test");
   nir_tex_instr *tex = nir_tex_instr_create(b.shader, 0);
   tex->op = op;
   tex->sampler_dim = dim;
   tex->texture_index = 1;
   tex->sampler_index = 5;
   tex->dest_type = nir_type_float32;
   nir_def_init(&tex->instr, &tex->def, 4, 32);
   nir_builder_instr_insert(&b, &tex->instr);
   assert(panfrost_nir_lower_res_indices(b.shader, arch));
   int index = nir_tex_instr_src_index(tex, nir_tex_src_sampler_handle);
   assert(index >= 0);
   const uint32_t handle = nir_src_as_uint(tex->src[index].src);
   assert(pan_res_handle_get_table(handle) == expected_table);
   assert(pan_res_handle_get_index(handle) == expected_index);
   ralloc_free(b.shader);
}
""" + harness[end:]
harness = harness.replace("   nir_shader_tex_pass(shader, bind_fetch, nir_metadata_control_flow, NULL);",
                          """   const unsigned table = arch == 11 && EXPECT_K441 ? 7 : 3;
   verify_handle(arch, nir_texop_txf, GLSL_SAMPLER_DIM_1D, table, 0);
   verify_handle(arch, nir_texop_txf, GLSL_SAMPLER_DIM_2D, table, 0);
   verify_handle(arch, nir_texop_txf, GLSL_SAMPLER_DIM_3D, table, 0);
   verify_handle(arch, nir_texop_txf, GLSL_SAMPLER_DIM_CUBE, table, 0);
   verify_handle(arch, nir_texop_txf, GLSL_SAMPLER_DIM_BUF, 3, 0);
   verify_handle(arch, nir_texop_txf, GLSL_SAMPLER_DIM_RECT, 3, 0);
   verify_handle(arch, nir_texop_txf_ms, GLSL_SAMPLER_DIM_MS, 3, 0);
   verify_handle(arch, nir_texop_txl, GLSL_SAMPLER_DIM_2D, 3, 5);
   panfrost_nir_lower_res_indices(shader, arch);""")
harness = harness.replace("   nir_print_shader(shader, stdout);",
                          """   struct panfrost_sysvals sysvals = {0};
   panfrost_nir_lower_sysvals(shader, arch, &sysvals);
   nir_print_shader(shader, stdout);""")
(out / "test-native.c").write_text(harness)
sysvals_src = repo / "build/mesa26-linux/mesa-26.3.1" / driver / "pan_nir_lower_sysvals.c"
sysvals_obj = f"{driver}/libpanfrost.a.p/{sysvals_src.name}.o"
sysvals = out / "native-sysvals.o"
compile_obj(sysvals_obj, sysvals_obj, sysvals_src.name, sysvals_src, sysvals)
shaders = ["mip_read0", "mip_read1", "mip_read2", "lod_matrix_fetch1",
           "lod_center_const", "lod_center_linear", "lod_center_nearest", "rt2_fetch", "lod_mixed"]
mixed = (base / "lod_center_const.ll").read_text().replace("lod_center_const", "lod_mixed")
mixed = mixed.replace("define <4 x float>", """declare { <4 x float>, i8 } @air.read_texture_2d.v4f32(ptr addrspace(1), <2 x i32>, i32)
define <4 x float>""")
mixed = mixed.replace("  ret <4 x float> %color", """  %pixel = fptoui <2 x float> %xy to <2 x i32>
  %read = call { <4 x float>, i8 } @air.read_texture_2d.v4f32(ptr addrspace(1) %tex, <2 x i32> %pixel, i32 2)
  %exact = extractvalue { <4 x float>, i8 } %read, 0
  %sum = fadd <4 x float> %color, %exact
  ret <4 x float> %sum""")
(out / "lod_mixed.ll").write_text(mixed)
for shader in shaders:
    root = out if shader == "lod_mixed" else base
    run([host / "usr/lib/llvm-20/bin/llvm-as", root / f"{shader}.ll", "-o", out / f"{shader}.bc"])

result = {}
for variant, source in (
    ("baseline", repo / "build/mesa26-linux/mesa-26.3.1" / driver / "pan_nir_lower_res_indices.c"),
    ("fixed", out / "mesa" / driver / "pan_nir_lower_res_indices.c"),
):
    objects = [out / f"{variant}-{kind}.o" for kind in ("probe", "lower")]
    compile_obj(obj, obj, "pan_nir_lower_res_indices.c", out / "test-native.c", objects[0],
                ("-I../mesa-26.3.1/src/compiler/air", f"-DEXPECT_K441={int(variant == 'fixed')}"))
    compile_obj(obj, obj, "pan_nir_lower_res_indices.c", source, objects[1])
    exe = out / f"test-native-{variant}"
    run([a for arg in cmd(tool, tool) for a in
         ([exe] if arg == tool else [*objects, sysvals, "src/compiler/air/libair.a"] if arg == tool_obj else [arg])])
    for arch in (11, 12):
        for shader in shaders:
            asm = run([exe, str(arch), out / f"{shader}.bc"], capture_output=True, text=True).stdout
            (out / f"{variant}-v{arch}-{shader}.asm").write_text(asm)
            result[variant, arch, shader] = asm

for arch in (11, 12):
    for shader in shaders:
        baseline, fixed = (result[k, arch, shader] for k in ("baseline", "fixed"))
        if arch == 11 and shader == "lod_mixed":
            assert "0x20001800, 0x02000000" in baseline
            assert "0x20003800, 0x02000000" in fixed
            assert "TEX_FETCH." in fixed and "TEX_SINGLE." in fixed
        elif arch != 11 or shader not in shaders[:4]:
            assert baseline == fixed, (arch, shader)
        elif shader.startswith("mip_read"):
            lod = int(shader[-1])
            assert f"0x20001800, 0x{lod << 24:08x}" in baseline
            assert f"0x20003800, 0x{lod << 24:08x}" in fixed
            assert re.search(r"\bTEX_FETCH\.", fixed)
        else:
            assert "0x20011800, 0x00000000" in baseline
            assert "0x20013800, 0x00000000" in fixed
            assert re.search(r"\bTEX_FETCH\.", fixed)
print("PASS native v11 table 7, explicit LOD 0–2, slot 1 runtime LOD, mixed inline sampling, filtered/MRT and v12 byte equality")

"""Compile and disassemble each synthetic Valhall v11 LOD fixture."""
from pathlib import Path
import re
import sys

root=Path.cwd()
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here.parent/"ui-k434-valhall-fetch"))
from build import command, host, mesa, out, run

native=mesa/"native"
tool="src/panfrost/clc/panfrost_compile"
tool_obj=tool+".p/pan_compile.c.o"
code=out/"compile-lod.c"
code.write_bytes((here.parent/"ui-k434-valhall-fetch/test-fetch.c").read_bytes())
with (here/"native-compile.patch").open("rb") as f:
    run(["patch","--fuzz=0",code],native,stdin=f)
obj=out/"compile-lod.o"
exe=out/"compile-lod"
args=command(native,tool,tool_obj)
run([obj if x==tool_obj else str(obj)+".d" if x==tool_obj+".d" else code if x.endswith("/pan_compile.c") else x
     for x in args]+["-I../mesa-26.3.1/src/compiler/air"],native)
args=command(native,tool,tool)
run([x for a in args for x in ([exe] if a==tool else [obj,"src/compiler/air/libair.a"] if a==tool_obj else [a])],native)
fixtures = ["lod_fetch0","lod_fetch1","lod_filtered_const","lod_filtered_nearest","lod_filtered_linear"]
if (out/"lod_center_const.ll").is_file():
    fixtures += ["lod_center_const","lod_center_nearest","lod_center_linear"]
if (out/"lod_matrix_fetch1.ll").is_file():
    fixtures.append("lod_matrix_fetch1")
for name in fixtures:
    shader=out/(name+".bc")
    run([host/"usr/lib/llvm-20/bin/llvm-as",out/(name+".ll"),"-o",shader],native)
    iface=run([native/"src/compiler/air/air2nir","--interface",shader],native,capture_output=True,text=True).stdout
    if name in ("lod_fetch0", "lod_matrix_fetch1"):
        assert "kind=5\tindex=0" in iface, iface
    if not name.endswith("_const"):
        assert "index=0\tsize=4\tname=lod" in iface, iface
    asm=run([exe,11,shader],native,capture_output=True,text=True).stdout
    (out/(name+".asm")).write_text(asm)
    op=next(l for l in asm.splitlines() if re.search("TEX_(FETCH|SINGLE|SAMPLE)",l))
    if name.startswith("lod_fetch") or name == "lod_matrix_fetch1":
        assert "TEX_FETCH" in op and ".texel_offset." in op
    else:
        assert "TEX_SINGLE" in op and ".explicit." in op
    print(name,op.strip())

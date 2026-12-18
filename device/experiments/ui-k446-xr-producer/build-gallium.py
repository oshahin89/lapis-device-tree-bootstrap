#!/usr/bin/env python3
"""Relink exact K445 and replace three diagnostic-only native objects."""
import hashlib
import os
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import sys

repo = Path.cwd()
out = Path(sys.argv[1]).resolve()
base = repo / "artifacts/.gpu-k445-producer.XnPhSq"
k441 = repo / "artifacts/.gpu-k441-txf.jJJhyL"
k443 = repo / "artifacts/.gpu-k445-producer.XnPhSq"
build = repo / "build/mesa26-linux/build"
host = Path(os.environ.get("MESA_HOST", Path.home() / ".local/opt/mesa-host"))
ninja = Path(os.environ.get("MESA_NINJA", Path.home() / ".local/opt/mesa-venv/bin/ninja"))
env = os.environ | {"LD_LIBRARY_PATH": f"{host}/usr/lib/x86_64-linux-gnu:{host}/usr/lib/llvm-20/lib", "ZERO_AR_DATE": "1"}
target = "src/gallium/targets/lapis/liblapis_gallium.dylib"
obj = target + ".p/lapis_target.c.o"
driver = "src/gallium/drivers/panfrost"


def run(args, **kwargs):
    return subprocess.run(args, cwd=build, env=env, check=True, **kwargs)


commands = run([ninja, "-t", "commands", target], capture_output=True, text=True).stdout
outputs = {}
for line in commands.splitlines():
    args = shlex.split(line)
    if "-o" in args:
        outputs[args[args.index("-o")+1]] = args

replacements = {
    obj: k443 / "lapis_target.o",
    driver + "/libpanfrost.a": k441 / "libpanfrost.a",
    driver + "/libpanfrost-v11.a": base / "libpanfrost-v11.a",
    "liblapis_drm.a": repo / "artifacts/.gpu-k442-live-views.59XDav/liblapis_drm.a",
}


def link(path):
    run([path if arg == target else replacements.get(arg, arg) for arg in outputs[target]])


link(out / "baseline.dylib")
assert (out / "baseline.dylib").read_bytes() == (k443 / "k445-raw.dylib").read_bytes()
print("K445 exact raw Gallium relink verified", flush=True)
dest = out / "lapis_target.o"
run([dest if a == obj else str(dest) + ".d" if a == obj + ".d"
     else out / "lapis_target.c" if a.endswith("/lapis_target.c") else a for a in outputs[obj]])
replacements[obj] = dest
archive=driver+"/libpanfrost-v11.a"
command_obj=archive+".p/pan_cmdstream.c.o"
command_out=out/"pan_cmdstream.c.o"
run([command_out if a==command_obj else str(command_out)+".d" if a==command_obj+".d"
     else out/"pan_cmdstream.c" if a.endswith("/pan_cmdstream.c") else a for a in outputs[command_obj]])
command_archive=out/"libpanfrost-v11.a"
shutil.copyfile(base/"libpanfrost-v11.a",command_archive)
run([host/"usr/lib/llvm-20/bin/llvm-ar","rD",command_archive,command_out])
replacements[archive]=command_archive
common_archive=driver+"/libpanfrost.a"
shader_obj=common_archive+".p/pan_shader.c.o"
shader_out=out/"pan_shader.c.o"
run([shader_out if a==shader_obj else str(shader_out)+".d" if a==shader_obj+".d"
     else out/"pan_shader.c" if a.endswith("/pan_shader.c") else a for a in outputs[shader_obj]])
common_out=out/"libpanfrost.a"
shutil.copyfile(k441/"libpanfrost.a",common_out)
run([host/"usr/lib/llvm-20/bin/llvm-ar","rD",common_out,shader_out])
replacements[common_archive]=common_out
link(out / "k446-raw.dylib")
signed = out / "liblapis_gallium.dylib"
shutil.copyfile(out / "k446-raw.dylib", signed)
theos = Path(os.environ.get("THEOS", Path.home() / "theos"))
run([theos / "toolchain/linux/iphone/bin/install_name_tool", "-id",
     "/hakios/lib/liblapis_gallium.dylib", signed])
with signed.open("r+b") as file:
    file.seek(8)
    file.write(struct.pack("<I", 0x80000002))
run([repo / "reference/ldid/ldid", "-Cadhoc", "-S", signed])
print("K446 signed Gallium", hashlib.sha256(signed.read_bytes()).hexdigest())

#!/usr/bin/env python3
"""Relink the one changed Gallium object without modifying the Mesa build tree."""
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
out.mkdir(parents=True, exist_ok=True)
old = repo / "artifacts/.gpu-k429-r32float-build.7BJzH0/gallium"
stage = old / "lapis_target.c"
source = stage.read_text()
assert hashlib.sha256(source.encode()).hexdigest() == (
    "921971e05506c07957ded02a68aead88f9636ef640d8b560a1b767925ff5fa01"
)
patch = (repo / "tools/mesa/patches26/0001-lapis-panfrost-gallium-ios.patch").read_text()
start = patch.index("+/* CPU transfer of a specific mip")
end = patch.index("+PUBLIC int\n+lapis_gpu_tex_write(", start)
fix = "\n".join(line[1:] for line in patch[start:end].splitlines()) + "\n"
start = source.index("/* the CPU's copy of a region")
end = source.index("PUBLIC int\nlapis_gpu_tex_write(", start)
fixed = out / "lapis_target.c"
fixed.write_text(source[:start] + fix + source[end:])

# Read commands only, then redirect all compilation/link outputs to the
# isolated directory. Everything except lapis_target.c comes from K429's
# existing archive graph. Require a byte-exact baseline reproduction.
build = repo / "build/mesa26-linux/build"
target = "src/gallium/targets/lapis/liblapis_gallium.dylib"
obj = target + ".p/lapis_target.c.o"
ninja = Path(os.environ.get("MESA_NINJA", Path.home() / ".local/opt/mesa-venv/bin/ninja"))
commands = subprocess.check_output([ninja, "-t", "commands", target], cwd=build, text=True)
compile_cmd, link_cmd = [shlex.split(line) for line in commands.splitlines() if obj in line]
host = Path(os.environ.get("MESA_HOST", Path.home() / ".local/opt/mesa-host"))
env = os.environ.copy()
env["LD_LIBRARY_PATH"] = f"{host}/usr/lib/x86_64-linux-gnu:{host}/usr/lib/llvm-20/lib"
env["ZERO_AR_DATE"] = "1"


def relink(src, dest):
    dest.mkdir()
    obj_out = dest / "lapis_target.o"
    cmd = [str(obj_out) if arg == obj else str(obj_out) + ".d" if arg == obj + ".d"
           else str(src) if arg.endswith("/lapis_target.c") else arg for arg in compile_cmd]
    subprocess.run(cmd, check=True, cwd=build, env=env)
    lib = dest / "liblapis_gallium.dylib"
    cmd = [str(lib) if arg == target else str(obj_out) if arg == obj else arg for arg in link_cmd]
    subprocess.run(cmd, check=True, cwd=build, env=env)
    return lib


baseline = relink(stage, out / "baseline")
if baseline.read_bytes() != (old / "fixed/liblapis_gallium.dylib").read_bytes():
    raise SystemExit("K429 baseline relink differs from the archived library")
print("K429 baseline raw Gallium reproduced byte for byte")
candidate = relink(fixed, out / "fixed")
signed = out / "liblapis_gallium.dylib"
shutil.copy2(candidate, signed)
theos = Path(os.environ.get("THEOS", Path.home() / "theos"))
subprocess.run([theos / "toolchain/linux/iphone/bin/install_name_tool",
                "-id", "/hakios/lib/liblapis_gallium.dylib", signed], check=True)
with signed.open("r+b") as file:
    file.seek(8)
    file.write(struct.pack("<I", 0x80000002))
subprocess.run([repo / "reference/ldid/ldid", "-Cadhoc", "-S", signed], check=True)
print("K432 signed Gallium", hashlib.sha256(signed.read_bytes()).hexdigest())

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
old = repo / "artifacts/.gpu-shader-cache-k422"
stage = old / "lapis_target.c"
source = stage.read_text()
assert hashlib.sha256(source.encode()).hexdigest() == (
    "183430bfe8386523236f40be27940aa00f55b0c9f7364897b96b74b98a5688a8"
)
patch = (repo / "tools/mesa/patches26/0001-lapis-panfrost-gallium-ios.patch").read_text()
before = "      for (unsigned i = 0; i < 8; i++) {"
anchor = "      r->blend.independent_blend_enable = 1;\n"
assert source.count(anchor + before) == 1
lines = patch.splitlines()
at = lines.index("+" + anchor.rstrip("\n"))
fix = "\n".join(line[1:] for line in lines[at:at + 3])
assert "r->blend.max_rt = " in fix and "i <= r->blend.max_rt" in fix
fixed = out / "lapis_target.c"
fixed.write_text(source.replace(anchor + before, fix))

# Read commands only, then redirect all compilation/link outputs to the
# isolated directory. Everything except lapis_target.c comes from K422's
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
if baseline.read_bytes() != (old / "raw/liblapis_gallium.dylib").read_bytes():
    raise SystemExit("K422 baseline relink differs from the archived library")
print("K422 baseline raw Gallium reproduced byte for byte")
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
print("K429 signed Gallium", hashlib.sha256(signed.read_bytes()).hexdigest())

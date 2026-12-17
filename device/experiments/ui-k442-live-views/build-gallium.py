#!/usr/bin/env python3
"""Relink K441 unchanged except the two live trace objects."""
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
base = repo / "artifacts/.gpu-k441-txf.jJJhyL"
build = repo / "build/mesa26-linux/build"
host = Path(os.environ.get("MESA_HOST", Path.home() / ".local/opt/mesa-host"))
ninja = Path(os.environ.get("MESA_NINJA", Path.home() / ".local/opt/mesa-venv/bin/ninja"))
env = os.environ | {"LD_LIBRARY_PATH": f"{host}/usr/lib/x86_64-linux-gnu:{host}/usr/lib/llvm-20/lib",
                    "ZERO_AR_DATE": "1"}
target = "src/gallium/targets/lapis/liblapis_gallium.dylib"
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
    target + ".p/lapis_target.c.o": repo / "artifacts/.gpu-k432-mip-build.tlFLmZ/gallium/fixed/lapis_target.o",
    driver + "/libpanfrost.a": base / "libpanfrost.a",
    driver + "/libpanfrost-v11.a": base / "libpanfrost-v11.a",
}


def link(path):
    run([path if a == target else replacements.get(a, a) for a in outputs[target]])


link(out / "baseline.dylib")
assert (out / "baseline.dylib").read_bytes() == (base / "k441-raw.dylib").read_bytes()
print("K441 exact raw Gallium relink verified", flush=True)
for archive, member, source in (
    (driver + "/libpanfrost-v11.a", "pan_cmdstream.c.o", "pan_cmdstream.c"),
    ("liblapis_drm.a", "src_lapis-drm_lapis_drm.c.o", "lapis_drm.c"),
):
    obj = archive + ".p/" + member
    dest = out / member
    run([dest if a == obj else str(dest) + ".d" if a == obj + ".d"
         else out / source if a.endswith("/" + source) else a for a in outputs[obj]])
    candidate = out / Path(archive).name
    shutil.copyfile(replacements.get(archive, build / archive), candidate)
    run([host / "usr/lib/llvm-20/bin/llvm-ar", "rD", candidate, dest])
    replacements[archive] = candidate
    print("Trace object", member, flush=True)
link(out / "k442-raw.dylib")
signed = out / "liblapis_gallium.dylib"
shutil.copyfile(out / "k442-raw.dylib", signed)
theos = Path(os.environ.get("THEOS", Path.home() / "theos"))
run([theos / "toolchain/linux/iphone/bin/install_name_tool", "-id",
     "/hakios/lib/liblapis_gallium.dylib", signed])
with signed.open("r+b") as file:
    file.seek(8)
    file.write(struct.pack("<I", 0x80000002))
run([repo / "reference/ldid/ldid", "-Cadhoc", "-S", signed])
print("K442 signed Gallium", hashlib.sha256(signed.read_bytes()).hexdigest())

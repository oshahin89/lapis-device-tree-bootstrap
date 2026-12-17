#!/usr/bin/env python3
"""Stage the production Valhall fetch ABI over the exact K440 Gallium."""
import hashlib
import json
import os
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import sys

repo = Path.cwd()
out = Path(sys.argv[1]).resolve()
mesa = repo / "build/mesa26-linux/mesa-26.3.1"
build = mesa.parent / "build"
host = Path(os.environ.get("MESA_HOST", Path.home() / ".local/opt/mesa-host"))
ninja = Path(os.environ.get("MESA_NINJA", Path.home() / ".local/opt/mesa-venv/bin/ninja"))
env = os.environ.copy()
env.update(LD_LIBRARY_PATH=f"{host}/usr/lib/x86_64-linux-gnu:{host}/usr/lib/llvm-20/lib", ZERO_AR_DATE="1")
ar = host / "usr/lib/llvm-20/bin/llvm-ar"
driver = Path("src/gallium/drivers/panfrost")
target = "src/gallium/targets/lapis/liblapis_gallium.dylib"
k432 = repo / "artifacts/.gpu-k432-mip-build.tlFLmZ/gallium"
patch = repo / "tools/mesa/patches26/0003-lapis-valhall-txf-sampler.patch"


def run(args, **kwargs):
    return subprocess.run(args, cwd=build, env=env, check=True, **kwargs)


def uuid(path):
    data = path.read_bytes()
    offset = 32
    for _ in range(struct.unpack_from("<I", data, 16)[0]):
        cmd, size = struct.unpack_from("<II", data, offset)
        if cmd == 0x1b:
            return data[offset + 8:offset + 24]
        offset += size
    raise ValueError(f"Missing Mach-O UUID: {path}")


commands = run([ninja, "-t", "commands", target], capture_output=True, text=True).stdout
outputs = {}
for args in (shlex.split(line) for line in commands.splitlines()):
    if "-o" in args:
        outputs[args[args.index("-o") + 1]] = args

staged = out / "mesa"
(staged / driver).mkdir(parents=True)
for name in ("pan_csf.c", "pan_cmdstream.h", "pan_nir_lower_res_indices.c"):
    shutil.copyfile(mesa / driver / name, staged / driver / name)
with patch.open("rb") as stream:
    subprocess.run(["patch", "--fuzz=0", "-p1"], cwd=staged, stdin=stream, check=True)

lapis_obj = target + ".p/lapis_target.c.o"
replacements = {lapis_obj: k432 / "fixed/lapis_target.o"}


def link(dest, replacements):
    run([dest if arg == target else replacements.get(arg, arg) for arg in outputs[target]])


baseline = out / "baseline.dylib"
link(baseline, replacements)
assert baseline.read_bytes() == (k432 / "fixed/liblapis_gallium.dylib").read_bytes()
print("Verified exact K440 raw Gallium baseline", flush=True)

for arch, src in (("", "pan_nir_lower_res_indices.c"), ("-v11", "pan_csf.c")):
    archive = f"{driver}/libpanfrost{arch}.a"
    obj = f"{archive}.p/{src}.o"
    staged_obj = out / Path(obj).name
    source = staged / driver / src
    run([staged_obj if arg == obj else str(staged_obj) + ".d" if arg == obj + ".d"
         else source if arg.endswith("/" + src) else arg for arg in outputs[obj]])
    staged_archive = out / Path(archive).name
    shutil.copyfile(build / archive, staged_archive)
    run([ar, "rD", staged_archive, staged_obj])
    replacements[archive] = staged_archive
    print(f"Replaced only {Path(obj).name} in {Path(archive).name}", flush=True)
    if src == "pan_nir_lower_res_indices.c":
        (out / "lowering-compile.json").write_text(json.dumps(outputs[obj]))

candidate = out / "k441-raw.dylib"
link(candidate, replacements)
assert uuid(candidate) != uuid(baseline)
dest = out / "liblapis_gallium.dylib"
shutil.copyfile(candidate, dest)
theos = Path(os.environ.get("THEOS", Path.home() / "theos"))
run([theos / "toolchain/linux/iphone/bin/install_name_tool", "-id", "/hakios/lib/liblapis_gallium.dylib", dest])
with dest.open("r+b") as file:
    file.seek(8)
    file.write(struct.pack("<I", 0x80000002))
run([repo / "reference/ldid/ldid", "-Cadhoc", "-S", dest])
assert uuid(dest) == uuid(candidate)
print(f"K441 Gallium UUID {uuid(dest).hex()} and SHA-256 {hashlib.sha256(dest.read_bytes()).hexdigest()}")

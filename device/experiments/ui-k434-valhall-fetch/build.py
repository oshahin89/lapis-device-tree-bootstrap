#!/usr/bin/env python3
"""Rebuild one Panfrost compiler object and relink the verified K432 Gallium."""
import hashlib
import os
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import sys

repo = Path.cwd()
here = Path(__file__).resolve().parent
out = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=True)
mesa = repo / "build/mesa26-linux"
k432 = Path(Path("artifacts/.gpu-k432-mip-build-latest").read_text().strip())
archive = "src/panfrost/compiler/libpanfrost_compiler.a"
obj = archive + ".p/pan_nir_lower_tex.c.o"
source = mesa / "mesa-26.3.1/src/panfrost/compiler/pan_nir_lower_tex.c"
target = "src/gallium/targets/lapis/liblapis_gallium.dylib"
lapis_obj = target + ".p/lapis_target.c.o"
fixture = k432 / "gallium/fixed/lapis_target.o"
host = Path(os.environ.get("MESA_HOST", Path.home() / ".local/opt/mesa-host"))
ninja = Path(os.environ.get("MESA_NINJA", Path.home() / ".local/opt/mesa-venv/bin/ninja"))
theos = Path(os.environ.get("THEOS", Path.home() / "theos"))
env = os.environ.copy()
env["LD_LIBRARY_PATH"] = f"{host}/usr/lib/x86_64-linux-gnu:{host}/usr/lib/llvm-20/lib"
env["ZERO_AR_DATE"] = "1"


def run(args, build=mesa / "build", **kwargs):
    return subprocess.run([str(a) for a in args], cwd=build, env=env, check=True, **kwargs)


def command(build, target, output):
    lines = run([ninja, "-t", "commands", target], build, capture_output=True, text=True).stdout.splitlines()
    return next(args for line in reversed(lines) if (args := shlex.split(line)) and
                "-o" in args and args[args.index("-o") + 1] == output)


def compile_lowering(build, src, dest):
    args = command(build, obj, obj)
    run([dest if a == obj else str(dest) + ".d" if a == obj + ".d"
         else src if a.endswith("/pan_nir_lower_tex.c") else a for a in args], build)


def link_gallium(dest, compiler):
    args = command(mesa / "build", target, target)
    run([dest if a == target else compiler if a == archive else fixture if a == lapis_obj
         else a for a in args])


def install_signed(source_binary, dest):
    shutil.copy2(source_binary, dest)
    run([theos / "toolchain/linux/iphone/bin/install_name_tool",
         "-id", "/hakios/lib/liblapis_gallium.dylib", dest])
    with dest.open("r+b") as f:
        f.seek(8)
        f.write(struct.pack("<I", 0x80000002))
    run([repo / "reference/ldid/ldid", "-Cadhoc", "-S", dest])


def stage_source():
    assert hashlib.sha256(source.read_bytes()).hexdigest() == (
        "e1c827b346b952becb3f655ff4ecca7b513d1b9bbb9e44fa6db1f22156cb2570"
    )
    staged = out / source.name
    shutil.copy2(source, staged)
    with (here / "valhall-fetch.patch").open("rb") as patch:
        run(["patch", "--fuzz=0", staged], stdin=patch)
    return staged


if __name__ == "__main__":
    staged = stage_source()
    baseline = out / "k432-raw.dylib"
    link_gallium(baseline, archive)
    assert baseline.read_bytes() == (k432 / "gallium/fixed/liblapis_gallium.dylib").read_bytes()
    print("K432 Gallium reproduced byte for byte")
    corrected_obj = out / Path(obj).name
    compile_lowering(mesa / "build", staged, corrected_obj)
    corrected_archive = out / Path(archive).name
    shutil.copy2(mesa / "build" / archive, corrected_archive)
    run([host / "usr/lib/llvm-20/bin/llvm-ar", "rD", corrected_archive, corrected_obj])
    corrected = out / "k434-raw.dylib"
    link_gallium(corrected, corrected_archive)
    assert corrected.read_bytes() != baseline.read_bytes()
    install_signed(corrected, out / "liblapis_gallium.dylib")

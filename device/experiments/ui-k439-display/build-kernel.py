#!/usr/bin/env python3
"""Relink the archived K431 kernel with exactly three diagnostic objects."""
import json
from pathlib import Path
import shlex
import struct
import subprocess
import sys

repo = Path.cwd()
out = Path(sys.argv[1]).resolve()
base = repo / "artifacts/.gpu-k431-charge-build.fuu2Dz"
objdir = repo / "artifacts/.gpu-content-audit/xnu-build-src/BUILD/obj/DEVELOPMENT_ARM64_BCM2837"
deps = repo / "reference/xnu-12377-hakios-deps"


def normalized(data):
    offset = 32
    for _ in range(struct.unpack_from("<I", data, 16)[0]):
        command, size = struct.unpack_from("<II", data, offset)
        if command == 0x1B:
            return data[:offset + 8] + bytes(16) + data[offset + 24:]
        offset += size
    raise ValueError("Missing kernel UUID")


replacements = {}
for dirname, obj, dep, source, original in (
    ("bsd", "ufs.o", "ufs.d", "ufs.c", objdir / "bsd/DEVELOPMENT/ufs.o"),
    ("bsd", "lapis_gpu.o", "lapis_gpu.d", "lapis_gpu.c", objdir / "bsd/DEVELOPMENT/lapis_gpu.o"),
    ("iokit", "MiniIOMobileFramebuffer.cpo", "MiniIOMobileFramebuffer.cpd",
     "MiniIOMobileFramebuffer.cpp", base / "MiniIOMobileFramebuffer.cpo"),
):
    job = json.JSONDecoder().raw_decode((objdir / dirname / "DEVELOPMENT" / (obj + ".json")).read_text())[0]
    mapping = {job["file"]: str(out / source), obj: str(out / obj), dep: str(out / dep)}
    args = [mapping.get(arg, arg) for arg in job["arguments"]]
    subprocess.run(args + ["-I" + str(Path(job["file"]).parent)], cwd=job["directory"], check=True)
    replacements[str(original)] = str(out / obj)

link = shlex.split((objdir / ".LDFLAGS").read_text().strip("\n\x00"))
link[0] = str(Path(args[0]).with_name("clang++"))
link.extend(["--target=arm64-apple-darwin", "-isysroot", str(deps / "sdk/iPhoneOS16.5.xnu.sdk"),
             "--ld-path=" + str(deps / "host/bin/ld64")])
archives = shlex.split((objdir / "mach.development.bcm2837.link/mach.development.bcm2837.linkarchives").read_text())


def relink(filelist, stem):
    raw, result = (out / (stem + suffix) for suffix in (".unstripped", ".macho"))
    subprocess.run(link + ["-filelist", str(filelist), "lastkerneldataconst.o",
                           "lastkernelconstructor.o", "nonlto.o", "version.o", "-o", str(raw)] +
                   archives, cwd=objdir, check=True)
    subprocess.run([deps / "host/bin/strip", "-S", "-x", raw, "-o", result], check=True)
    return result


assert normalized(relink(base / "link.filelist", "baseline").read_bytes()) == normalized((base / "kernel.macho").read_bytes())
print("Baseline relink matches archived kernel except LC_UUID", flush=True)
lines = (base / "link.filelist").read_text().splitlines()
assert all(lines.count(key) == 1 for key in replacements)
filelist = out / "link.filelist"
filelist.write_text("\n".join(replacements.get(line, line) for line in lines) + "\n")
relink(filelist, "kernel")
print("Changed kernel objects:", ", ".join(Path(key).name for key in replacements))

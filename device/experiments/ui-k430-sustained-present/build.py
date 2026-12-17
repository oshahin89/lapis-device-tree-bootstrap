#!/usr/bin/env python3
"""Build the two tracing objects from the staged K419/K427 sources."""
import hashlib
import json
import os
from pathlib import Path
import shlex
import struct
import subprocess
import sys

repo = Path.cwd()
here = Path(__file__).resolve().parent
out = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=True)
k419 = repo / "artifacts/.gpu-present-cache-live"
k424 = repo / "artifacts/.gpu-k424-iosurface-cpu"
k427 = repo / "artifacts/.gpu-k427-live-texture"
k429 = Path("artifacts/.gpu-k429-r32float-build-latest").read_text().strip()
k429 = Path(k429).resolve()
objdir = repo / "artifacts/.gpu-content-audit/xnu-build-src/BUILD/obj/DEVELOPMENT_ARM64_BCM2837"
deps = repo / "reference/xnu-12377-hakios-deps"
tools = deps / "host/bin"


def stage(base, name, digest):
    data = (base / name).read_bytes()
    assert hashlib.sha256(data).hexdigest() == digest
    new = out / name
    new.write_bytes(data)
    subprocess.run(["patch", "--fuzz=0", "-d", out, "-p1", "-i", here / (name + ".patch")], check=True)
    return new


def normalize_uuid(data):
    off = 32
    for _ in range(struct.unpack_from("<I", data, 16)[0]):
        cmd, size = struct.unpack_from("<II", data, off)
        if cmd == 0x1B:
            return data[:off + 8] + bytes(16) + data[off + 24:]
        off += size
    raise ValueError("missing Mach-O UUID")


fb = stage(k419, "MiniIOMobileFramebuffer.cpp",
           "ea0fb5adac292f39c0017c0260e90879ae1fa4f9416df11132f7722060927fb2")
core = stage(k427, "lapis_hakios_metal.c",
             "684eec952dd33c95a589854b06c22e7474a345cb29669650b1bfa04700a6d430")
record = json.JSONDecoder().raw_decode(
    (objdir / "iokit/DEVELOPMENT/MiniIOMobileFramebuffer.cpo.json").read_text()
)[0]
source = Path(record["file"])
obj = out / "MiniIOMobileFramebuffer.cpo"
replacements = {
    str(source): str(fb), "MiniIOMobileFramebuffer.cpo": str(obj),
    "MiniIOMobileFramebuffer.cpd": str(obj) + ".d",
}
args = [replacements.get(a, a) for a in record["arguments"]]
subprocess.run(args + ["-I" + str(source.parent)], cwd=record["directory"], check=True)

link = shlex.split((objdir / ".LDFLAGS").read_text().strip("\n\x00"))
link[0] = str(Path(record["arguments"][0]).with_name("clang++"))
link += ["--target=arm64-apple-darwin", "-isysroot", str(deps / "sdk/iPhoneOS16.5.xnu.sdk"),
         "--ld-path=" + str(tools / "ld64")]
archives = shlex.split((objdir / "mach.development.bcm2837.link/mach.development.bcm2837.linkarchives").read_text())


def relink(filelist, stem):
    unstripped = out / (stem + ".unstripped")
    stripped = out / (stem + ".macho")
    subprocess.run(link + ["-filelist", str(filelist), "lastkerneldataconst.o",
                           "lastkernelconstructor.o", "nonlto.o", "version.o",
                           "-o", str(unstripped)] + archives, cwd=objdir, check=True)
    subprocess.run([tools / "strip", "-S", "-x", unstripped, "-o", stripped], check=True)
    return stripped


baseline = relink(k424 / "link.filelist", "baseline")
assert normalize_uuid(baseline.read_bytes()) == normalize_uuid((k424 / "kernel.macho").read_bytes())
print("K424 kernel relink matches archived bytes except LC_UUID", flush=True)
fl = out / "link.filelist"
old_list = (k424 / "link.filelist").read_text().splitlines()
old_obj = str(k419 / "MiniIOMobileFramebuffer.cpo")
assert old_list.count(old_obj) == 1
fl.write_text("\n".join(str(obj) if line == old_obj else line for line in old_list) + "\n")
relink(fl, "kernel")
env = os.environ | {
    "LAPIS_REPO": str(repo), "LAPIS_TEST_DEVICE": "1",
    "HAKIOS_CA_SOURCE": str(repo / "artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"),
    "LAPIS_CORE_SOURCE": str(core), "LAPIS_RT2_SOURCE": str(k429),
    "LAPIS_CONTENT_TEST_SOURCE": str(k429 / "lapis_content_test.m"),
}
subprocess.run(["bash", k429 / "build-staged.sh", k429 / "gallium/liblapis_gallium.dylib",
                out / "out"], env=env, check=True)
assert (out / "out/lapis_content_test").read_bytes() == (k429 / "root/bin/lapis_content_test").read_bytes()
print("K429 standalone regression binary matches byte for byte")

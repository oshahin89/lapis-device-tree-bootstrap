#!/usr/bin/env python3
"""Build the charging-window trace from the staged K430 sources."""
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
k430 = Path(Path("artifacts/.gpu-k430-sustained-present-latest").read_text().strip())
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


fb = stage(k430, "MiniIOMobileFramebuffer.cpp",
           "c7d6ddadadf8a257db2979dd3208e941ce9f2be4f22a251d1805a6082b2fda76")
core = stage(k430, "lapis_hakios_metal.c",
             "c36216d1bfdc800a4cc0964084747796e57df39bc8e9da816eedb482f245529e")
battery = stage(repo / "device/xnu27-patches/lapis_touch", "lapis_battery.c",
                "ea048170d990769019099f928a51084af99f4eeb43343ca659bd3b5f87e22b36")


def compile_object(path, description, original_obj, original_dep):
    record = json.JSONDecoder().raw_decode((objdir / description).read_text())[0]
    source = Path(record["file"])
    obj = out / original_obj
    replacements = {
        str(source): str(path), original_obj: str(obj),
        original_dep: str(obj) + ".d",
    }
    args = [replacements.get(a, a) for a in record["arguments"]]
    subprocess.run(args + ["-I" + str(source.parent)], cwd=record["directory"], check=True)
    return obj, Path(args[0])


obj, clang = compile_object(fb, "iokit/DEVELOPMENT/MiniIOMobileFramebuffer.cpo.json",
                            "MiniIOMobileFramebuffer.cpo", "MiniIOMobileFramebuffer.cpd")
bat, _ = compile_object(battery, "bsd/DEVELOPMENT/lapis_battery.o.json",
                        "lapis_battery.o", "lapis_battery.d")

link = shlex.split((objdir / ".LDFLAGS").read_text().strip("\n\x00"))
link[0] = str(clang.with_name("clang++"))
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


baseline = relink(k430 / "link.filelist", "baseline")
assert normalize_uuid(baseline.read_bytes()) == normalize_uuid((k430 / "kernel.macho").read_bytes())
print("K430 kernel relink matches archived bytes except LC_UUID", flush=True)
fl = out / "link.filelist"
old_list = (k430 / "link.filelist").read_text().splitlines()
replacements = {
    str(k430 / "MiniIOMobileFramebuffer.cpo"): str(obj),
    str(objdir / "bsd/DEVELOPMENT/lapis_battery.o"): str(bat),
}
assert all(old_list.count(entry) == 1 for entry in replacements)
fl.write_text("\n".join(replacements.get(line, line) for line in old_list) + "\n")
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

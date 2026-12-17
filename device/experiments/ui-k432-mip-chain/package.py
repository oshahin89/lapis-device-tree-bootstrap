#!/usr/bin/env python3
"""Package one of the LAPIS mip experiments."""
import argparse
import hashlib
from pathlib import Path
import shutil
import struct
import subprocess
import sys

sys.path[:0] = ["tools", "tools/ios-sweet", "reference/hakios-xnu-kernel/tools/apfs"]
import apfs
import lapis_boot_pack as boot
import lapis_lz4 as lz4
import mkpayload

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("output", type=Path)
mode = parser.add_mutually_exclusive_group()
mode.add_argument("--control", action="store_true")
mode.add_argument("--valhall-fetch", action="store_true")
options = parser.parse_args()
out = options.output.resolve()
k431 = Path(Path("artifacts/.gpu-k431-charge-build-latest").read_text().strip())
old = Path(Path("artifacts/.gpu-k432-mip-build-latest").read_text().strip()) if options.control else k431
baseline_name = "k432-mip-chaina.img" if options.control else "k431-charge-windowa.img"
baseline_hash = ("5db60df1c5224466a02245e9e11128664ad161e62626092676b0940785a5b4c4" if options.control
                 else "375d267c2e310774e653432c3fb6290a3f4f6ae53449c875d74cf24c2eb5b4b8")
audit = Path("artifacts/.gpu-content-audit")
new_root = out / "root"
paths = {
    "/bin/lapis_content_test": out / "out/lapis_content_test",
    "/lib/HakiosMetal.bundle/HakiosMetal": out / "out/HakiosMetal.bundle/HakiosMetal",
}
if options.valhall_fetch:
    old = Path(Path("artifacts/.gpu-k433-mip-build-latest").read_text().strip())
    baseline_name = "k433-mip-controla.img"
    baseline_hash = "103b1aead9ec18bf56fcde8e8f75b9ddab35518feb92637c4afdc8a0d3e40f86"
    paths = {"/lib/liblapis_gallium.dylib": out / "liblapis_gallium.dylib"}
elif not options.control:
    paths["/lib/liblapis_gallium.dylib"] = out / "gallium/liblapis_gallium.dylib"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def inventory(path):
    container = apfs.Container(str(path))
    try:
        volume = apfs.pick_volume(container, "root")
        entries = {}
        for name, _, file_id, kind in apfs.walk(volume, apfs.ROOT_DIR_INO_NUM):
            inode = volume.inode(file_id)
            metadata = (kind, inode.mode, inode.owner, inode.group)
            entries[name] = (metadata, digest(inode.contents()) if inode.is_reg or inode.is_link else "")
        return entries
    finally:
        container.close()


shutil.copytree(old / "root", new_root, symlinks=True)
for name, candidate in paths.items():
    with (new_root / name.lstrip("/")).open("wb") as f:
        f.write(candidate.read_bytes())

subprocess.run([sys.executable, "reference/hakios-xnu-kernel/tools/apfs/mkapfs.py",
                "-z", "-o", out / "root.apfs", f"root={new_root}"], check=True)
a, b = inventory(old / "root.apfs"), inventory(out / "root.apfs")
assert a.keys() == b.keys()
assert {p for p in a if a[p] != b[p]} == paths.keys()
for p, path in paths.items():
    assert a[p][0] == b[p][0] and b[p][1] == digest(path.read_bytes())
print(f"Verified APFS inventory ({len(a)} entries). Changed paths: {', '.join(sorted(paths))}")

stock = Path("device/os4011_readback/boot.img").read_bytes()
baseline = (old / baseline_name).read_bytes()
assert digest(stock) == "93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90"
assert digest(baseline) == baseline_hash
raw = lz4.decompress(boot.verify_layout(stock, baseline)["kernel"])
payload_offset = raw.index(b"SWEETXNU\x01\0\0\0")
android_offset, = struct.unpack_from("<Q", raw, 0x20)
cmdline = raw[payload_offset + mkpayload.CMDLINE:payload_offset + mkpayload.SEG_TABLE]
args = cmdline.split(b"\0", 1)[0].decode()
tokens = set(args.split())
assert {"lapisgpu=1", "metal=1", "metal_diag=1", "lapismodem_state=45"} <= tokens
assert not any(t.startswith("metal_c0=") for t in tokens)


def payload(rd, kernel):
    return mkpayload.build(str(kernel),
                           str(audit / "k414-adt-repack.bin"), args,
                           str(audit / "k414-ramdisk0.apfs"), str(rd))[0]


base = payload(old / "root.apfs", k431 / "kernel.macho")
new = payload(out / "root.apfs", k431 / "kernel.macho")
assert raw[payload_offset:payload_offset + len(base)] == base
assert payload_offset + max(len(base), len(new)) <= android_offset
assert not any(raw[payload_offset + len(base):android_offset])
combined = raw[:payload_offset] + new + bytes(android_offset - payload_offset - len(new)) + raw[android_offset:]
image = boot.assemble(baseline, lz4.compress(combined))
assert len(image) == len(stock) == 67108864
assert lz4.decompress(boot.verify_layout(stock, image)["kernel"]) == combined
name = ("k434-valhall-fetcha.img" if options.valhall_fetch else
        "k433-mip-controla.img" if options.control else "k432-mip-chaina.img")
(out / name).write_bytes(image)
(out / "SHA256SUMS").write_text(f"{digest(image)}  {name}\n")
print(f"Verified boot image, reconstructed {baseline_name}, verified ADT configuration, boot arguments and Android tail")
print(digest(image), name)

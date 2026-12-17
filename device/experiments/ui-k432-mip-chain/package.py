#!/usr/bin/env python3
"""Package K431 with exact-mip Gallium, adapter and regression."""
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

out = Path(sys.argv[1]).resolve()
old = Path(Path("artifacts/.gpu-k431-charge-build-latest").read_text().strip())
audit = Path("artifacts/.gpu-content-audit")
new_root = out / "root"
paths = {
    "/lib/liblapis_gallium.dylib": out / "gallium/liblapis_gallium.dylib",
    "/bin/lapis_content_test": out / "out/lapis_content_test",
    "/lib/HakiosMetal.bundle/HakiosMetal": out / "out/HakiosMetal.bundle/HakiosMetal",
}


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
print(f"Verified APFS inventory ({len(a)} entries): only Gallium, the adapter and the standalone test changed")

stock = Path("device/os4011_readback/boot.img").read_bytes()
baseline = (old / "k431-charge-windowa.img").read_bytes()
assert digest(stock) == "93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90"
assert digest(baseline) == "375d267c2e310774e653432c3fb6290a3f4f6ae53449c875d74cf24c2eb5b4b8"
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


base = payload(old / "root.apfs", old / "kernel.macho")
new = payload(out / "root.apfs", old / "kernel.macho")
assert raw[payload_offset:payload_offset + len(base)] == base
assert payload_offset + max(len(base), len(new)) <= android_offset
assert not any(raw[payload_offset + len(base):android_offset])
combined = raw[:payload_offset] + new + bytes(android_offset - payload_offset - len(new)) + raw[android_offset:]
image = boot.assemble(baseline, lz4.compress(combined))
assert len(image) == len(stock) == 67108864
assert lz4.decompress(boot.verify_layout(stock, image)["kernel"]) == combined
name = "k432-mip-chaina.img"
(out / name).write_bytes(image)
(out / "SHA256SUMS").write_text(f"{digest(image)}  {name}\n")
print("Verified boot image, reconstructed K431 baseline, verified ADT configuration, boot arguments and Android tail")
print(digest(image), name)

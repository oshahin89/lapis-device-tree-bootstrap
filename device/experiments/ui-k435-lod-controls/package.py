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
mode.add_argument("--center-controls", action="store_true")
mode.add_argument("--isolated-base", type=Path, metavar="K436_DIRECTORY")
mode.add_argument("--matrix-base", type=Path, metavar="K437_DIRECTORY")
mode.add_argument("--retention-base", type=Path, metavar="K438_DIRECTORY")
mode.add_argument("--fetch-base", type=Path, metavar="K439_DIRECTORY")
mode.add_argument("--txf-base", type=Path, metavar="K440_DIRECTORY")
mode.add_argument("--live-base", type=Path, metavar="K441_DIRECTORY")
mode.add_argument("--view-base", type=Path, metavar="K442_DIRECTORY")
mode.add_argument("--spatial-base", type=Path, metavar="K443_DIRECTORY")
mode.add_argument("--nonfinite-base", type=Path, metavar="K447_DIRECTORY")
parser.add_argument("--early-readback", action="store_true")
mode.add_argument("--runtime-replay-base", type=Path, metavar="K446_DIRECTORY")
mode.add_argument("--xr-producer-base", type=Path, metavar="K445_DIRECTORY")
mode.add_argument("--producer-base", type=Path, metavar="K444_DIRECTORY")
parser.add_argument("--producer-readback", action="store_true")
parser.add_argument("--readback", action="store_true")
parser.add_argument("--pattern", action="store_true")
options = parser.parse_args()
if options.pattern and not options.fetch_base:
    parser.error("--pattern requires --fetch-base")
out = options.output.resolve()
k431 = Path(Path("artifacts/.gpu-k431-charge-build-latest").read_text().strip())
old = Path(Path("artifacts/.gpu-k433-mip-build-latest").read_text().strip())
baseline_name = "k433-mip-controla.img"
baseline_hash = "103b1aead9ec18bf56fcde8e8f75b9ddab35518feb92637c4afdc8a0d3e40f86"
if options.isolated_base:
    old = options.isolated_base
    baseline_name = "k436-centered-lodsa.img"
    baseline_hash = "2b645108399d37942600a04cf7abeb1c302ca67c64d99cde4656d5ad1b787159"
if options.matrix_base:
    old = options.matrix_base
    baseline_name = "k437-isolated-lodsa.img"
    baseline_hash = "93935c70c5a5531a8990a01d273bbcd6b64cac1c00c9f51342780d87f65eb3fb"
if options.retention_base:
    old = options.retention_base
    baseline_name = "k438-sampler-matrix-v2a.img"
    baseline_hash = "a9525e5f1386fa8d0c98f0dc82aa29d57f8e558e73353f6d87c49d77ebba6ea1"
if options.fetch_base:
    old = options.fetch_base
    baseline_name = "k439-display-retentiona.img"
    baseline_hash = "49eae65647220d5d03c08ebc0e59ba8a6fc8ffc46705c1c7084da8965fe0337f"
if options.txf_base:
    old = options.txf_base
    baseline_name = "k440-explicit-fetch-a.img"
    baseline_hash = "7f168c20d553450c95b3679da3e4dd347794068ebe067cd457f70340419538f2"
if options.live_base:
    old = options.live_base
    baseline_name = "k441-valhall-txf-a.img"
    baseline_hash = "0b7d9aaad6c7ffd0d75606f75e1d8a7080ed323ddd7c604e8adab1fb9e0976ee"
if options.view_base:
    old = options.view_base
    baseline_name = "k442-live-views-a.img"
    baseline_hash = "c6a9c0593a5b19c1d5855b2bb015cbbd5c531ce35128889f57d5840fdaa2fe22"
if options.spatial_base:
    old = options.spatial_base
    baseline_name = "k443-native-views-a.img"
    baseline_hash = "bb54646c5380805ccfca79ba808b61cf5bfa71dff3a422fdcb2bb1ceb6991855"
if options.readback and not options.spatial_base:
    parser.error("--readback requires --spatial-base")
if options.early_readback and not options.nonfinite_base:
    parser.error("--early-readback requires --nonfinite-base")
if options.nonfinite_base:
    old = options.nonfinite_base
    baseline_name = "k447-runtime-replay-a.img"
    baseline_hash = "a3799f5b00c284db73339a43b32e78a0f8fb35379e0822ceda861cf58f93da73"
if options.runtime_replay_base:
    old = options.runtime_replay_base
    baseline_name = "k446-xr-producer-a.img"
    baseline_hash = "cecb371fd7fec6af0532b256590fa1fd899ff7803c8dca431645f78cc4637455"
if options.xr_producer_base:
    old = options.xr_producer_base
    baseline_name = "k445-producer-a.img"
    baseline_hash = "6f0c9ee56781ccdbfceecaa92bd1f386c7d517f76a842c219890bfe3c7b4794d"
if options.producer_base:
    old = options.producer_base
    baseline_name = "k444-spatial-a.img"
    baseline_hash = "13e5b8aec38421be859cda12a98b4938fd83a28646e81666378b68eeef020a11"
if options.producer_readback and not options.producer_base:
    parser.error("--producer-readback requires --producer-base")
audit = Path("artifacts/.gpu-content-audit")
new_root = out / "root"
paths = {"/bin/lapis_content_test": out / "out/lapis_content_test"}
if options.txf_base or options.live_base or options.view_base or options.producer_base or options.xr_producer_base or options.runtime_replay_base or options.nonfinite_base:
    paths["/lib/liblapis_gallium.dylib"] = out / "liblapis_gallium.dylib"
if options.view_base or options.readback or options.producer_base or options.xr_producer_base or options.runtime_replay_base or options.nonfinite_base:
    paths["/lib/HakiosMetal.bundle/HakiosMetal"] = out / "out/HakiosMetal.bundle/HakiosMetal"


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


old_kernel_dir = (Path("artifacts/.gpu-k439-display.4V7UOy") if (options.txf_base or options.live_base or options.view_base or options.spatial_base or options.producer_base or options.xr_producer_base or options.runtime_replay_base or options.nonfinite_base) else
                  old if options.fetch_base else k431)
old_kernel = old_kernel_dir / "kernel.macho"
base = payload(old / "root.apfs", old_kernel)
new_kernel = out / "kernel.macho" if options.retention_base else old_kernel
new = payload(out / "root.apfs", new_kernel)
assert raw[payload_offset:payload_offset + len(base)] == base
assert payload_offset + max(len(base), len(new)) <= android_offset
assert not any(raw[payload_offset + len(base):android_offset])
combined = raw[:payload_offset] + new + bytes(android_offset - payload_offset - len(new)) + raw[android_offset:]
image = boot.assemble(baseline, lz4.compress(combined))
assert len(image) == len(stock) == 67108864
assert lz4.decompress(boot.verify_layout(stock, image)["kernel"]) == combined
name = ("k448-early-readback-a.img" if options.early_readback else
        "k448-nonfinite-a.img" if options.nonfinite_base else
        "k447-runtime-replay-a.img" if options.runtime_replay_base else
        "k446-xr-producer-a.img" if options.xr_producer_base else
        "k445-readback-a.img" if options.producer_readback else
        "k445-producer-a.img" if options.producer_base else
        "k444-readback-a.img" if options.readback else
        "k444-spatial-a.img" if options.spatial_base else
        "k443-native-views-a.img" if options.view_base else
        "k442-live-views-a.img" if options.live_base else
        "k441-valhall-txf-a.img" if options.txf_base else
        "k440-presentation-a.img" if options.pattern else
        "k440-explicit-fetch-a.img" if options.fetch_base else
        "k439-display-retentiona.img" if options.retention_base else
        "k438-sampler-matrix-v2a.img" if options.matrix_base else
        "k437-isolated-lodsa.img" if options.isolated_base else
        "k436-centered-lodsa.img" if options.center_controls else "k435-lod-controlsa.img")
(out / name).write_bytes(image)
(out / "SHA256SUMS").write_text(f"{digest(image)}  {name}\n")
print(f"Verified boot image, reconstructed {baseline_name}, verified ADT configuration, boot arguments and Android tail")
print(digest(image), name)

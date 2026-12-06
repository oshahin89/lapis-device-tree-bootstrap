#!/bin/bash
# The official way to package an iOS build for lapis (device/lapis_dual_boot.md):
# one boot_b image with Android by default and iOS on Volume up.
#   tools/lapis_dual_image.sh PAYLOAD.bin OUT.img [PROBE]
# PROBE (optional, e.g. tvib): a shim probe run on Volume down instead; it ends
# with "press Power = Android": the probe's screen is kept in pstore
# (/sys/fs/pstore/console-ramoops-0), so tests need no PC or photos.
# LAPIS_CMDLINE (optional) goes into the boot header cmdline, which LK appends
# to Android's kernel command line (e.g. boot-time trace events). LK puts
# "root=/dev/ram " over the first 20 characters, so start it with a pad word.
# build/gpu/mali_csffw.bin (pulled from the phone, not in git), when present and LAPIS_NO_GPUFW is unset,
# rides along at load base + 0x3800000 for the xnu GPU driver.
# PAYLOAD is a SWEETXNU payload from tools/ios-sweet/mkpayload.py. Only writes
# files; flash OUT.img from rooted Android with
#   dd if=OUT.img of=/dev/block/by-name/boot_b bs=4M && sync
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
PAYLOAD=$(realpath "${1:?usage: lapis_dual_image.sh PAYLOAD.bin OUT.img}")
OUT=$(realpath -m "${2:?usage: lapis_dual_image.sh PAYLOAD.bin OUT.img}")
# LAPIS_STOCK: the Android boot image whose kernel the default path chains (default: the HyperOS 4 readback),
# LAPIS_STOCK_SHA256 its expected hash (os4011_readback: 93887bd1...)
STOCK=$(realpath "${LAPIS_STOCK:-$ROOT/device/hyperos4_readback/boot.img}")
"$ROOT/tools/lapis_shim/build.sh" "$ROOT/build/dual_build" dual ${3:-} >/dev/null
python3 "$ROOT/tools/lapis_boot_pack.py" "$STOCK" "$OUT" --image "$ROOT/build/dual_build/Image" \
	--append "$PAYLOAD" --android ${LAPIS_CMDLINE:+--cmdline "$LAPIS_CMDLINE"} \
	$( [ -z "${LAPIS_NO_GPUFW:-}" ] && [ -f "$ROOT/build/gpu/mali_csffw.bin" ] && echo --gpufw "$ROOT/build/gpu/mali_csffw.bin" ) \
	--expect-stock-sha256 "${LAPIS_STOCK_SHA256:-a01d0f11fb35c95f7410df5a27c379edaec65bbef01ab994c74b88579f6bd6c5}"

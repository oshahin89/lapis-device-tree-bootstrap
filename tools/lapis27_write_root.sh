#!/bin/bash
# Write the iOS 27 system image (mkimage26.py output) into the phone's iosroot partition over adb, and check
# what landed there byte for byte (device/lapis_ios27_plan.md).
#
#   tools/lapis27_write_root.sh IMAGE.apfs              (default: ~/ios27/system27-prune.apfs)
#
# iosroot is sdc92 on LUN 2, 100 GiB since 2026-12-07 (16 GiB before): the image takes its start, up to 24 GiB
# (var_store's "darwin" begins there); the sweetlog area (its last 1025 blocks of 4 KiB, where the xnu-12377
# kernel saves its console) is left alone. As with iOS 16, the image is first
# copied onto the phone (adb push to /data/local/tmp, its SHA-256 checked there), then dd copies it into
# iosroot on the phone itself, and the same number of bytes is read back and compared. Needs root (Magisk su)
# on Android and the image's size free in /data. This overwrites what is in iosroot (the iOS 16 root), which
# the user agreed to on 2026-11-29.
set -euo pipefail
IMG=${1:-$HOME/ios27/system27-prune.apfs}
PART=/dev/block/by-name/iosroot
[ -f "$IMG" ] || { echo "no image $IMG" >&2; exit 1; }
size=$(stat -c %s "$IMG")
[ $((size % 4096)) -eq 0 ] || { echo "image size $size is not whole 4 KiB blocks" >&2; exit 1; }
adb get-state > /dev/null || { echo "no phone on adb" >&2; exit 1; }

dev=$(adb shell su -c "readlink -f $PART" | tr -d '\r')
psize=$(adb shell su -c "blockdev --getsize64 $dev" | tr -d '\r')
echo "iosroot is $dev, $psize bytes; image $size bytes"
[ "$dev" = /dev/block/sdc92 ] || { echo "iosroot is not sdc92 (it was on 2026-11-29): stop" >&2; exit 1; }
[ "$psize" = 107374182400 ] || { echo "iosroot is not 100 GiB (it is since 2026-12-07): stop" >&2; exit 1; }
# var_store's "darwin" begins 24 GiB in (block 6291456): the image must end before it
[ "$size" -le $((6291456 * 4096)) ] || { echo "the image would reach the var_store area" >&2; exit 1; }

want=$(sha256sum "$IMG" | cut -c1-64)
echo "image sha256 $want"
TMP=/data/local/tmp/lapis-ios27-system.apfs
free=$(adb shell su -c "df -k /data | tail -1" | awk '{print $4}')
[ "$free" -gt $(((size >> 10) + 1048576)) ] || { echo "not enough room in /data (${free} KiB free)" >&2; exit 1; }
echo "copying the image onto the phone ..."
adb push "$IMG" "$TMP"
there=$(adb shell su -c "sha256sum $TMP" | cut -c1-64)
[ "$there" = "$want" ] || { echo "the copy on the phone differs ($there)" >&2; exit 1; }
echo "writing it into iosroot on the phone ..."
adb shell su -c "dd if=$TMP of=$dev bs=4194304 conv=fsync && sync"
blocks=$((size / 4096))
got=$(adb shell su -c "dd if=$dev bs=4096 count=$blocks 2>/dev/null | sha256sum" | cut -c1-64)
echo "read back    $got"
[ "$got" = "$want" ] || { echo "MISMATCH: iosroot does not hold the image" >&2; exit 1; }
echo "iosroot holds the image ($blocks blocks); the sweetlog area is untouched"
adb shell su -c "rm -f $TMP"

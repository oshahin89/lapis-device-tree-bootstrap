# Sourced by the entry points; Android Toybox, not the caller's PATH.
set -eu
export PATH=/system/bin:/system/xbin:/sbin
umask 077
BASE=/sdcard/Download/LapisLab
STOCK="$BASE/stock/boot_a-stock-OS4.0.11.0.XPPMIXM.img"
STOCK_HASH=93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90
BOOT=/dev/block/by-name/boot_a
OTHER=/dev/block/by-name/boot_b
SWEET=/dev/block/sdc92
BOOT_BYTES=67108864
LOG_BYTES=4198400
fail() { printf '%s\n' "STOP: $*" >&2; exit 1; }
digest() { out=$(sha256sum "$1") || return 1; printf '%s\n' "${out%% *}"; }
same() { [ "$1" = "$2" ] || fail "$3"; }
hex_sha() { [ "${#1}" -eq 64 ] && case "$1" in *[!0-9a-f]*) false ;; *) true ;; esac; }
id_ok() { case "$1" in ''|*[!a-zA-Z0-9._-]*) fail "Invalid build ID";; esac; }
size() { stat -c %s "$1"; }
identity() {
  for u in id getprop blockdev sha256sum readlink dd stat mktemp od tr date df sync mv cp head rm; do
    command -v "$u" >/dev/null || fail "Missing $u"
  done
  same "$(id -u)" 0 "Magisk root is required"
  same "$(getprop ro.product.device)" lapis "Wrong device"
  same "$(getprop ro.build.version.incremental)" OS4.0.11.0.XPPMIXM "Unexpected Android build"
  same "$(getprop sys.boot_completed)" 1 "Android has not completed boot"
  same "$(getprop ro.boot.slot_suffix)" _a "Slot _a is required; will not switch slots"
  same "$(readlink -f "$BOOT")" /dev/block/sdc38 "Unexpected boot_a path"
  same "$(readlink -f "$OTHER")" /dev/block/sdc69 "Unexpected boot_b path"
  [ -b "$BOOT" ] || fail "boot_a is not a block device"
  same "$(blockdev --getsize64 "$BOOT")" "$BOOT_BYTES" "Unexpected boot_a capacity"
}
image() {
  [ -f "$1" ] && [ ! -L "$1" ] || fail "Not a regular image: $1"
  same "$(size "$1")" "$BOOT_BYTES" "Wrong image size: $1"
  same "$(digest "$1")" "$2" "Wrong image SHA-256: $1"
}
test_image() {
  case "$1" in "$BASE"/images/*) ;; *) fail "Image must be in LapisLab/images";; esac
  f=${1##*/}
  id_ok "$f"
  same "$1" "$BASE/images/$f" "Image must be a direct child of images"
  same "$(readlink -f "$1")" "/storage/emulated/0/Download/LapisLab/images/$f" "Unexpected image path"
  hex_sha "$2" || fail "Expected lowercase full SHA-256"
  image "$1" "$2"
}
confirm() {
  [ -t 0 ] || fail "Interactive Termux is required"
  printf 'Type %s to proceed (nothing has been written): ' "$1"
  IFS= read -r line || fail "No confirmation"
  same "$line" "$1" "Confirmation did not match"
}
write_boot() {
  dd if="$1" of="$BOOT" bs=4194304 count=16 && sync && [ "$(digest "$BOOT")" = "$2" ]
}
stage_write() {
  # Private verified copies protect against shared-storage replacement after the prompt.
  write_dir=$(mktemp -d /data/local/tmp/lapislab-write.XXXXXX)
  trap 'rm -f "$write_dir/stock" "$write_dir/test"; rmdir "$write_dir"' EXIT
  cp "$STOCK" "$write_dir/stock"
  image "$write_dir/stock" "$STOCK_HASH"
}
status_line() {
  printf 'device=lapis android=%s rom=%s boot_completed=1 slot=_a\n' \
    "$(getprop ro.build.version.release)" "$(getprop ro.build.version.incremental)"
  printf 'boot_a=%s bytes=%s sha256=%s\n' "$(readlink -f "$BOOT")" "$BOOT_BYTES" "$(digest "$BOOT")"
}

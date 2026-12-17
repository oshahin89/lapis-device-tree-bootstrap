#!/system/bin/sh
. "${0%/*}/common.sh"
[ "$#" -eq 0 ] || fail "Usage: check-device.sh"
identity
status_line
printf 'boot_b=%s bytes=%s sha256=%s (read only)\n' "$(readlink -f "$OTHER")" "$(blockdev --getsize64 "$OTHER")" "$(digest "$OTHER")"
printf 'sweetlog_device=%s bytes=%s\n' "$SWEET" "$(blockdev --getsize64 "$SWEET")"
image "$STOCK" "$STOCK_HASH"
printf 'verified_stock=%s\n' "$STOCK_HASH"
df -k "$BASE"

#!/system/bin/sh
. "${0%/*}/common.sh"
dry=0
if [ "${1:-}" = --dry-run ]; then dry=1; shift; fi
[ "$#" -eq 1 ] && hex_sha "$1" || fail "Usage: restore-stock.sh [--dry-run] EXPECTED_CURRENT_TEST_SHA256"
identity
image "$STOCK" "$STOCK_HASH"
current=$(digest "$BOOT")
if [ "$current" = "$STOCK_HASH" ]; then printf 'Already stock; full readback verified. NO WRITE.\n'; exit 0; fi
same "$current" "$1" "boot_a does not contain the specified test"
if [ "$dry" -eq 1 ]; then printf 'Restore prerequisites OK; NO WRITE\n'; exit 0; fi
confirm RESTORE-STOCK-BOOT-A
stage_write
identity
same "$(digest "$BOOT")" "$1" "boot_a changed since preflight"
write_boot "$write_dir/stock" "$STOCK_HASH" || fail "Stock restore not verified. Do not reboot until boot_a is recovered"
printf 'Full stock boot_a readback verified: %s. No reboot performed.\n' "$STOCK_HASH"

#!/system/bin/sh
. "${0%/*}/common.sh"
dry=0
if [ "${1:-}" = --dry-run ]; then dry=1; shift; fi
[ "$#" -eq 2 ] || fail "Usage: flash-test.sh [--dry-run] IMAGE EXPECTED_SHA256"
identity
image "$STOCK" "$STOCK_HASH"
test_image "$1" "$2"
same "$(digest "$BOOT")" "$STOCK_HASH" "boot_a is not verified stock"
if [ "$dry" -eq 1 ]; then printf 'Preflight OK; NO WRITE\n'; exit 0; fi
printf 'Do not proceed without an independently available fastboot host and a matching verified stock copy off this phone.\n'
confirm FLASH-BOOT-A-WITH-RECOVERY
stage_write
cp "$1" "$write_dir/test"
image "$write_dir/test" "$2"
identity
same "$(digest "$BOOT")" "$STOCK_HASH" "boot_a changed since preflight"
if ! write_boot "$write_dir/test" "$2"; then
  if write_boot "$write_dir/stock" "$STOCK_HASH"; then fail "Test write failed; stock restored and verified"; fi
  fail "Rollback not verified. Do not reboot until boot_a is recovered"
fi
printf 'Full boot_a readback verified: %s. No reboot performed.\n' "$2"

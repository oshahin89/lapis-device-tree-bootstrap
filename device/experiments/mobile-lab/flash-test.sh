#!/system/bin/sh
. "${0%/*}/common.sh"
dry=0
from="$STOCK_HASH"
explicit=0
usage() { fail "Usage: flash-test.sh [--dry-run] [--from-sha256 PREVIOUS_SHA256] IMAGE EXPECTED_SHA256"; }
while [ "$#" -gt 0 ]; do
  case "$1" in
    --dry-run) [ "$dry" -eq 0 ] || usage; dry=1; shift;;
    --from-sha256)
      [ "$explicit" -eq 0 ] && [ "$#" -ge 2 ] || usage
      hex_sha "$2" || fail "Previous image must have a lowercase full SHA-256"
      from=$2; explicit=1; shift 2;;
    --*) usage;;
    *) break;;
  esac
done
[ "$#" -eq 2 ] || usage
receipt="${0%/*}/.verified-test-sha256"
known_previous() {
  # Bootstrap images already delivered and verified before this workflow existed.
  case "$1" in
    "$STOCK_HASH"|4fdf20597ae022af626cebc6a46bc0e02958a98dd13ff64a988005437ddc4034|3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064|851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934) return 0;;
  esac
  # Future tests become known only after this script verifies a complete write.
  [ -f "$receipt" ] && [ ! -L "$receipt" ] && [ "$(size "$receipt")" = 65 ] && [ "$(head -c 65 "$receipt")" = "$1" ]
}
identity
image "$STOCK" "$STOCK_HASH"
test_image "$1" "$2"
if [ "$explicit" -eq 1 ]; then
  known_previous "$from" || fail "Previous hash is not a known test or verified stock"
  same "$(digest "$BOOT")" "$from" "boot_a does not contain the specified previous image"
else
  same "$(digest "$BOOT")" "$STOCK_HASH" "boot_a is not verified stock"
fi
printf 'Verified current boot_a: %s\nVerified target: %s\nStock recovery: %s\n' "$from" "$2" "$STOCK_HASH"
if [ "$dry" -eq 1 ]; then printf 'Preflight OK; NO WRITE\n'; exit 0; fi
printf 'Do not proceed without an independently available fastboot host and a matching verified stock copy off this phone.\n'
confirm FLASH-BOOT-A-WITH-RECOVERY
stage_write
cp "$1" "$write_dir/test"
image "$write_dir/test" "$2"
identity
same "$(digest "$BOOT")" "$from" "boot_a changed since preflight"
if ! write_boot "$write_dir/test" "$2"; then
  if write_boot "$write_dir/stock" "$STOCK_HASH"; then fail "Test write failed; stock restored and verified"; fi
  fail "Rollback not verified. Do not reboot until boot_a is recovered"
fi
printf 'Full boot_a readback verified: %s. No reboot performed.\n' "$2"
# Record only a fully verified successful write, never a dry run or failed write.
# Failure to persist the receipt cannot undo a verified successful flash.
if record=$(mktemp "${0%/*}/.verified-test.XXXXXX"); then
  if [ ! -d "$receipt" ] && printf '%s\n' "$2" > "$record" && mv -f "$record" "$receipt"; then
    printf 'Saved verified test identity for a later explicit transition.\n'
  else
    rm -f "$record"
    printf 'Could not save verified test identity. Restore stock before the next test if its hash is not already known.\n' >&2
  fi
else
  printf 'Could not save verified test identity. Restore stock before the next test if its hash is not already known.\n' >&2
fi

#!/system/bin/sh
. "${0%/*}/common.sh"
[ "$#" -eq 1 ] || fail "Usage: collect-sweetlog.sh BUILD_ID"
id_ok "$1"
identity
[ -b "$SWEET" ] || fail "SWEETLOG source is not a block device"
same "$(blockdev --getsize64 "$SWEET")" 107374182400 "Unexpected SWEETLOG partition capacity"
[ -d "$BASE/logs" ] || fail "Missing private-transfer log directory"
stem=$(mktemp "$BASE/logs/$1-$(date -u +%Y%m%dT%H%M%SZ).XXXXXX")
dd if="$SWEET" of="$stem" bs=4096 skip=26213375 count=1025 || fail "Read failed; unverified file retained at $stem"
same "$(size "$stem")" "$LOG_BYTES" "Incomplete SWEETLOG; unverified file retained at $stem"
same "$(head -c 8 "$stem")" SWEETLOG "Invalid SWEETLOG header; unverified file retained at $stem"
mv -n "$stem" "$stem.bin"
[ ! -e "$stem" ] || fail "Did not replace existing log"
printf 'log=%s bytes=%s sha256=%s\n' "$stem.bin" "$LOG_BYTES" "$(digest "$stem.bin")"

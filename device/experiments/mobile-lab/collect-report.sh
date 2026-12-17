#!/system/bin/sh
. "${0%/*}/common.sh"
[ "$#" -ge 3 ] && [ "$#" -le 4 ] || fail "Usage: collect-report.sh BUILD_ID IMAGE EXPECTED_IMAGE_SHA256 [SWEETLOG]"
id_ok "$1"
[ -d "$BASE/reports" ] || fail "Missing reports directory"
report=$(mktemp "$BASE/reports/$1-$(date -u +%Y%m%dT%H%M%SZ).XXXXXX")
printf 'Report path: %s.txt\n' "$report"
if (
  printf 'build=%s\n' "$1"
  identity
  status_line
  test_image "$2" "$3"
  image "$STOCK" "$STOCK_HASH"
  printf 'experimental_sha256=%s verified=yes\nstock_sha256=%s verified=yes\n' "$3" "$STOCK_HASH"
  if [ "$#" -eq 4 ]; then
    log=${4##*/}
    id_ok "$log"
    same "$4" "$BASE/logs/$log" "Expected a log file in LapisLab/logs"
    [ -f "$4" ] && [ ! -L "$4" ] || fail "Not a regular log file"
    same "$(size "$4")" "$LOG_BYTES" "Unexpected log size"
    same "$(head -c 8 "$4")" SWEETLOG "Invalid SWEETLOG header"
    printf 'log=%s bytes=%s sha256=%s\n' "$log" "$LOG_BYTES" "$(digest "$4")"
  fi
  printf 'verification=OK\n'
) >"$report" 2>&1; then result=0; else result=1; fi
mv -n "$report" "$report.txt"
[ ! -e "$report" ] || fail "Did not replace existing report"
cat "$report.txt"
exit "$result"

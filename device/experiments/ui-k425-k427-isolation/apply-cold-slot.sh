#!/bin/sh
# Run under root from a verified Android session, using validated local copies.
# The caller verifies the cold archive format and uses the inactive slot only.
set -eu
set -o pipefail
test "$#" = 7
stage=$1
warm_slot=$2
warm_head_sha=$3
other_head_sha=$4
next_head_sha=$5
next_body_sha=$6
blocks=$7
case "$stage" in /data/local/tmp/lapis-cold.[a-zA-Z0-9]*) ;; *) exit 2 ;; esac
case "$stage" in *[!a-zA-Z0-9./-]*) exit 2 ;; esac
case "$warm_slot" in 0|1) ;; *) exit 2 ;; esac
case "$blocks" in ''|*[!0-9]*) exit 2 ;; esac
test "$blocks" -gt 0 && test "$blocks" -lt 524288
for sha in "$warm_head_sha" "$other_head_sha" "$next_head_sha" "$next_body_sha"; do
  test "${#sha}" = 64
  case "$sha" in *[!a-f0-9]*) exit 2 ;; esac
done
test "$(id -u)" = 0
test "$(getprop sys.boot_completed)" = 1
test "$(getprop ro.product.device)" = lapis
test "$(getprop ro.boot.slot_suffix)" = _a
test "$(getprop ro.build.version.incremental)" = OS4.0.11.0.XPPMIXM
test "$(cat /sys/class/block/sdc92/start)" = 290095040
test "$(cat /sys/class/block/sdc92/size)" = 209715200
file=/dev/block/sdc92
test -b "$file"
test "$(blockdev --getsz "$file")" = 209715200
major_minor=$(cat /sys/class/block/sdc92/dev)
if awk -v dev="$major_minor" '$3 == dev { found=1 } END { exit !found }' /proc/self/mountinfo; then exit 1; fi
warm=$((8388608 + 524288 * warm_slot))
target=$((8388608 + 524288 * (1 - warm_slot)))
test "$((target + 1 + blocks))" -le "$((target + 524288))"
hash_file() { sha256sum "$1" | cut -d' ' -f1; }
hash_range() {
  dd if="$file" bs=4096 skip="$1" count="$2" status=none | sha256sum | cut -d' ' -f1
}
test "$(hash_file /dev/block/by-name/boot_a)" = 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90
test "$(hash_range "$warm" 1)" = "$warm_head_sha"
test "$(hash_range "$target" 1)" = "$other_head_sha"
test "$(wc -c < "$stage/cold.head")" -eq 4096
test "$(wc -c < "$stage/cold.body")" -eq "$((blocks * 4096))"
test "$(hash_file "$stage/cold.head")" = "$next_head_sha"
test "$(hash_file "$stage/cold.body")" = "$next_body_sha"
# Crash-consistent handoff: never invalidate or overwrite the warm slot.
dd if=/dev/zero of="$file" bs=4096 seek="$target" count=1 conv=notrunc,fsync status=none
dd if="$stage/cold.body" of="$file" bs=4096 seek="$((target + 1))" count="$blocks" conv=notrunc,fsync status=none
blockdev --flushbufs "$file"
test "$(hash_range "$((target + 1))" "$blocks")" = "$next_body_sha"
test "$(hash_range "$warm" 1)" = "$warm_head_sha"
dd if="$stage/cold.head" of="$file" bs=4096 seek="$target" count=1 conv=notrunc,fsync status=none
blockdev --flushbufs "$file"
test "$(hash_range "$target" 1)" = "$next_head_sha"
test "$(hash_range "$warm" 1)" = "$warm_head_sha"
echo "Cold slot payload and finalized header verified. Original warm slot untouched."

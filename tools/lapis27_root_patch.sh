#!/system/bin/sh
# Apply a block patch of the iOS 27 system image (tools/lapis27_root_patch.py) to iosroot, on the phone itself.
#
#   su -c 'sh /sdcard/Download/lapis27_root_patch.sh apply   NAME'   (NAME.blocks + NAME.runs in Download)
#   su -c 'sh /sdcard/Download/lapis27_root_patch.sh restore NAME'   (puts back NAME.orig, kept by apply)
#   su -c 'sh /sdcard/Download/lapis27_root_patch.sh status  NAME'
#
# apply: every run is checked first (each must hold the old image's blocks, or already the new ones); if any holds
# something else nothing is written. Then the old blocks are kept in NAME.orig, the new ones written, and every run
# read back. Only blocks below 24 GiB (the image's area; var_store and the sweetlog are beyond) are ever touched.
DIR=${LAPIS_PATCH_DIR:-/sdcard/Download}
DEV=/dev/block/by-name/iosroot
[ -e "$DEV" ] || DEV=/dev/block/sdc92
# (LAPIS_TEST_DEV=FILE: tried on a copy of the image on a PC, never the phone's partition)
[ -n "$LAPIS_TEST_DEV" ] && DEV=$LAPIS_TEST_DEV
MODE=$1
NAME=$2
[ -n "$NAME" ] || { echo "usage: $0 apply|restore|status NAME"; exit 1; }
RUNS=$DIR/$NAME.runs
BLOCKS=$DIR/$NAME.blocks
ORIG=$DIR/$NAME.orig
[ -f "$RUNS" ] || { echo "no $RUNS"; exit 1; }
[ -n "$LAPIS_TEST_DEV" ] || [ "$(readlink -f $DEV)" = /dev/block/sdc92 ] || { echo "iosroot is not sdc92: stop"; exit 1; }
LIMIT=6291456

sha() { dd if="$1" bs=4096 skip=$2 count=$3 2>/dev/null | sha256sum | cut -c1-64; }

# check: prints old/new/other for every run; returns 1 if any run is "other"
check() {
	bad=0; nold=0; nnew=0
	while read start count off old new; do
		[ $((start + count)) -le $LIMIT ] || { echo "run $start+$count reaches past 24 GiB: stop"; return 1; }
		cur=$(sha $DEV $start $count)
		if [ "$cur" = "$new" ]; then nnew=$((nnew + 1))
		elif [ "$cur" = "$old" ] || [ "$old" = any ]; then nold=$((nold + 1))
		else bad=$((bad + 1)); echo "run at block $start ($count blocks): neither the old image nor the new"
		fi
	done < "$RUNS"
	echo "runs: $nold old, $nnew new, $bad other"
	[ $bad -eq 0 ]
}

case "$MODE" in
status)
	check
	;;
apply)
	# (sent in pieces of under 30 MB: NAME.blocks.gz.1, .2, ...)
	if [ ! -f "$BLOCKS" ] && [ ! -f "$BLOCKS.gz" ] && [ -f "$BLOCKS.gz.1" ]; then
		i=1; : > "$BLOCKS.gz.part"
		while [ -f "$BLOCKS.gz.$i" ]; do cat "$BLOCKS.gz.$i" >> "$BLOCKS.gz.part"; i=$((i + 1)); done
		mv "$BLOCKS.gz.part" "$BLOCKS.gz"
		echo "joined $((i - 1)) pieces"
	fi
	if [ ! -f "$BLOCKS" ] && [ -f "$BLOCKS.gz" ]; then
		echo "unpacking $BLOCKS.gz"
		gzip -dc "$BLOCKS.gz" > "$BLOCKS.part" && mv "$BLOCKS.part" "$BLOCKS"
	fi
	[ -f "$BLOCKS" ] || { echo "no $BLOCKS"; exit 1; }
	# the patch itself first: every run's new blocks as the runs file says
	while read start count off old new; do
		[ "$(sha "$BLOCKS" $off $count)" = "$new" ] || { echo "$BLOCKS is damaged (run at $start): nothing written"; exit 1; }
	done < "$RUNS"
	check || { echo "nothing written"; exit 1; }
	if [ ! -f "$ORIG" ]; then
		echo "keeping the old blocks in $ORIG"
		: > "$ORIG.part"
		while read start count off old new; do
			dd if=$DEV bs=4096 skip=$start count=$count 2>/dev/null >> "$ORIG.part"
		done < "$RUNS"
		mv "$ORIG.part" "$ORIG"
	fi
	echo "writing"
	while read start count off old new; do
		dd if="$BLOCKS" of=$DEV bs=4096 skip=$off seek=$start count=$count conv=notrunc 2>/dev/null
	done < "$RUNS"
	sync
	[ -n "$LAPIS_TEST_DEV" ] || echo 3 > /proc/sys/vm/drop_caches
	bad=0
	while read start count off old new; do
		[ "$(sha $DEV $start $count)" = "$new" ] || { bad=$((bad + 1)); echo "run at $start did not read back"; }
	done < "$RUNS"
	[ $bad -eq 0 ] && echo "OK: the patch $NAME is in iosroot" || { echo "FAILED: $bad runs"; exit 1; }
	;;
restore)
	[ -f "$ORIG" ] || { echo "no $ORIG"; exit 1; }
	o=0
	while read start count off old new; do
		dd if="$ORIG" of=$DEV bs=4096 skip=$o seek=$start count=$count conv=notrunc 2>/dev/null
		o=$((o + count))
	done < "$RUNS"
	sync
	[ -n "$LAPIS_TEST_DEV" ] || echo 3 > /proc/sys/vm/drop_caches
	bad=0
	while read start count off old new; do
		[ "$old" = any ] || [ "$(sha $DEV $start $count)" = "$old" ] || bad=$((bad + 1))
	done < "$RUNS"
	[ $bad -eq 0 ] && echo "OK: iosroot is back to the old image" || { echo "FAILED: $bad runs"; exit 1; }
	;;
*)
	echo "usage: $0 apply|restore|status NAME"; exit 1
	;;
esac

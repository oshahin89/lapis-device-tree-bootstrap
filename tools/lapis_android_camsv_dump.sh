#!/system/bin/sh
# lapis: read the camera SMI path (larb14, cam sub-commons, display common, infracfg bus protection, cam_vcore) while Android's camera streams, for the iOS camera port (CAMSV1 itself: 2026-12-08 dump).
# From Termux, start it in the background, then open the Camera app (photo mode) within 2 minutes and keep it in front
# until the phone buzzes:
#   su -c 'nohup sh /sdcard/Download/lapis_android_camsv_dump.sh > /sdcard/Download/lapis_camsv_run.txt 2>&1 &'
# Reads only (conninfra_dbg command 9: ioremap + readl of one word), only while CAMSV1 is powered (runtime active).
# Writes /sdcard/Download/lapis_camsv_smi_android.txt. No other blocks are read.
set -u
PATH=/system/bin:/system/xbin:/vendor/bin:$PATH
dbg=/proc/driver/conninfra_dbg
out=/sdcard/Download/lapis_camsv_smi_android.txt
[ "$(id -u)" = 0 ] && [ "$(getprop ro.product.device)" = lapis ] && [ -w "$dbg" ] || { echo 'needs root on lapis'; exit 1; }
dev=$(ls -d /sys/devices/platform/soc/1a100000.camsv* 2>/dev/null | head -1)
dt=$(ls -d /sys/firmware/devicetree/base/soc/camsv*1a100000* 2>/dev/null | head -1)
[ -n "$dev" ] && [ -n "$dt" ] || { echo 'CAMSV1 not found'; exit 1; }
active() { [ "$(cat $dev/power/runtime_status 2>/dev/null)" = active ]; }
# (the camera closes when Termux is in front: wait up to 120 s for it to open, then 3 s more for the preview)
n=0
while ! active; do
  n=$((n + 1)); [ $n -gt 120 ] && { echo 'CAMSV1 never started (camera not opened in 120 s)'; exit 1; }
  sleep 1
done
echo 'camera open: dumping, keep the Camera app in front'
sleep 3
tmp=/sdcard/Download/lapis_camsv_dmesg.txt
dmesg -w > $tmp 2>/dev/null &
wpid=$!
sleep 1
printf 'db9db9\n' > $dbg
{
  echo "lapis camera SMI path dump $(date)"
  echo "node $dt"
  echo "reg-names: $(cat $dt/reg-names | tr '\0' ' ')"
  echo "reg: $(od -An -tx1 $dt/reg | tr -d '\n')"
  for p in iommus mediatek,camsv-id mediatek,cammux-id mediatek,larbs; do
    [ -f "$dt/$p" ] && echo "$p: $(od -An -tx1 $dt/$p | tr -d '\n')"
  done
} > $out
dump() { # base_hex count_words
  b=$(($1)); i=0
  while [ $i -lt $2 ]; do
    if [ $((i % 16)) = 0 ] && ! active; then echo "STOPPED: CAMSV1 went idle at $1+$((i*4))" >> $out; return 1; fi
    printf '9 %x\n' $((b + i * 4)) > $dbg
    i=$((i + 1))
  done
}
ok=1
# only the parts the iOS port needs (about 1100 words): inner central (tags 1-8), inner DMA (img ports, stg), inner SCQ,
# outer central's first 0x200, camsys_main's top, larb 13/14's port controls (0x380..)
regs='0x10001c10:8 0x10001c20:4 0x1b204000:16 0x1a002000:256 0x1a006000:256 0x1b203000:256 0x1e801000:256'
echo "regions: $regs" >> $out
for r in $regs; do
  dump ${r%%:*} ${r##*:} || { ok=0; break; }
done
sleep 2
kill $wpid 2>/dev/null
grep -o 'AP register read, reg address:0x[0-9a-f]*, value:0x[0-9a-f]*' $tmp | sed 's/AP register read, reg address:/R /; s/, value:/ /' >> $out
rm -f $tmp
echo "done ok=$ok: $(grep -c '^R ' $out) words in $out"
# a buzz when it is over, so the camera can be closed
cmd vibrator_manager synced -f oneshot 600 >/dev/null 2>&1 || cmd vibrator vibrate 600 >/dev/null 2>&1 || true

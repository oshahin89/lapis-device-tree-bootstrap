#!/system/bin/sh
# Capture one 32-bit RX filter setting and selected command metadata only.
# Default observes a normal scan. --cycle is opted in separately.
set -eu
mode=${1:---scan}
case "$mode" in --scan|--cycle) ;; *) exit 2;; esac
base=/sys/kernel/tracing
module=wlan_drv_gen4m_6878
group=lapis_filter_$$
inst=$base/instances/$group
made=0
toggle_pending=0
probes=
state() { cat /sys/class/net/wlan0/operstate 2>/dev/null || true; }
cleanup() {
    rc=$?
    trap - EXIT
    if [ "$toggle_pending" = 1 ]; then svc wifi enable || rc=1; fi
    if [ "$made" = 1 ]; then
        printf '0\n' > "$inst/tracing_on" || rc=1
        printf '0\n' > "$inst/events/enable" || rc=1
        rmdir "$inst" || rc=1
    fi
    for event in $probes; do
        printf '%s\n' "-:$group/$event" >> "$base/kprobe_events" || rc=1
    done
    [ "$rc" != 0 ] || echo trace_removed=1
    exit "$rc"
}
trap cleanup EXIT
trap 'exit 1' INT TERM HUP
test "$(id -u)" = 0
test "$(getprop ro.product.device)" = lapis
test "$(getprop ro.build.version.incremental)" = OS4.0.11.0.XPPMIXM
test "$(getprop ro.boot.slot_suffix)" = _a
test "$(getprop sys.boot_completed)" = 1
test "$(state)" = up
test "$(cmd wifi get-country-code)" = 'Wifi Country Code = EG'
test "$(sha256sum /dev/block/by-name/boot_a | cut -d' ' -f1)" = 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90
test "$(sha256sum /vendor/lib/modules/$module.ko | cut -d' ' -f1)" = 3332b5b3964c5dbadff30d112f34002678d88c634b95e559a6b63bab8418f5a2
echo stock_boot_and_module_verified=1
boot=$(cat /proc/sys/kernel/random/boot_id)
mkdir "$inst"; made=1
add() {
    event=$1; shift
    printf 'p:%s/%s %s:%s\n' "$group" "$event" "$module" "$*" >> "$base/kprobe_events"
    probes="$probes $event"
}
printf '0\n' > "$inst/tracing_on"
printf '64\n' > "$inst/buffer_size_kb"
printf 'global\n' > "$inst/trace_clock"
# Exact pinned module: +0x98 is its BL to wlanSendSetQueryCmd. x22
# holds the final filter structure, w7 is the payload size (68).
add rxf 'wlanoidSetPacketFilter+0x98 mask=+0(%x22):x32 len=%x7:u32'
# The compiled OID path builds the final mask separately at SP+32.
# At its call, x8 points to that same slot; w7 is again 68.
add rxf_oid 'wlanoidSetCurrentPacketFilter+0x15c mask=+0(%x8):x32 len=%x7:u32'
add tx 'halWpdmaWriteCmd cid=+0x24(+0x78(%x1)):u8 pkt=+0x25(+0x78(%x1)):u8 total=+0x6c(%x1):u32'
add done 'nicEventScanDone scanseq=+12(%x1):u8'
echo 'len == 68' > "$inst/events/$group/rxf/filter"
echo 'len == 68' > "$inst/events/$group/rxf_oid/filter"
echo 'pkt == 160 && ((cid == 10 && total == 132) || (cid == 17 && total == 76) || (cid == 3 && total == 1256))' > "$inst/events/$group/tx/filter"
printf '1\n' > "$inst/events/$group/enable"
: > "$inst/trace"
printf '1\n' > "$inst/tracing_on"
if [ "$mode" = --cycle ]; then
    toggle_pending=1
    svc wifi disable
    sleep 2
    svc wifi enable
    toggle_pending=0
    sleep 6
fi
cmd wifi start-scan >/dev/null
sleep 5
printf '0\n' > "$inst/tracing_on"
awk '
function val(k,   i,a){for(i=1;i<=NF;i++){split($i,a,"=");if(a[1]==k)return a[2]}return ""}
function ts(   i,t){for(i=1;i<=NF;i++)if($i~/^[0-9]+\.[0-9]+:$/){t=$i;sub(/:$/,"",t);return t+0}return -1}
/: (rxf|rxf_oid|tx|done):/ {
    now=ts()
    if(now<0){bad++; next}
    if(!start) start=now
    ms=(now-start)*1000
    if($0~/: rxf(_oid)?:/){
        m=val("mask"); n=val("len")
        if(m!~/^0x[0-9a-fA-F]+$/ || n!=68){bad++; next}
        path=($0~/: rxf_oid:/ ? "oid" : "helper")
        printf "t_ms=%.1f rx_filter_mask=%s length=%d path=%s\n",ms,m,n,path; filters++
        if(!scans) before_filters++
    }else if($0~/: tx:/){
        c=val("cid"); n=val("total")
        if(c!~/^[0-9]+$/ || n!~/^[0-9]+$/){bad++; next}
        printf "t_ms=%.1f tx_cid=0x%02x total=%d\n",ms,c,n
        if(c==3) scans++; if(c==10){ filter_tx++; if(!scans) before_tx++ }
    }else{ printf "t_ms=%.1f scan_done\n",ms; done++ }
}
END{printf "filter_calls=%d filter_tx=%d scan_entries=%d scan_done=%d malformed=%d\n",filters,filter_tx,scans,done,bad;printf "pre_first_scan_filter_calls=%d pre_first_scan_filter_tx=%d\n",before_filters,before_tx;if(!scans || !done || bad)exit 1}' "$inst/trace"
test "$(cat /proc/sys/kernel/random/boot_id)" = "$boot"
test "$(state)" = up
echo android_boot_unchanged=1 wlan0_up=1

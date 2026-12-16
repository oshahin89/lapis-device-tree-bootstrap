#!/system/bin/sh
# Lapis: record how stock Android joins the saved Wi-Fi network (for the iOS 27 lw_join).
# Run on the phone as root, connected to a saved network:  su -c sh /sdcard/Download/lapis_join_trace.sh
# Wi-Fi is switched off and on once; the phone reconnects by itself. Output: /sdcard/Download/lapis_join_trace.txt
# Recorded: command IDs/lengths, TX descriptors, the non-address fields of the join commands, the frame types.
# Never recorded: network names, MAC addresses, keys (key material is never stored or printed: the key probe keeps
# only the first 16 bytes of ADD_REMOVE_KEY, and the address bytes in those are zeroed before printing).
set -eu
base=/sys/kernel/tracing
module=wlan_drv_gen4m_6878
group=lapis_join_$$
inst=$base/instances/$group
out=/sdcard/Download/lapis_join_trace.txt
probes=
cycle=0
scan_changed=0
created=0
state() { cat /sys/class/net/wlan0/operstate 2>/dev/null || true; }
has_ip() { ip -4 addr show wlan0 2>/dev/null | grep -q ' inet '; }
cleanup() {
    rc=$?
    trap - EXIT
    if [ "$created" = 1 ]; then
        printf '0\n' > "$inst/tracing_on" || rc=1
        printf '0\n' > "$inst/events/enable" || rc=1
        rmdir "$inst" || rc=1
    fi
    for event in $probes; do
        printf '%s\n' "-:$group/$event" >> "$base/kprobe_events" || rc=1
    done
    if [ "$cycle" = 1 ]; then svc wifi enable >&2 || rc=1; fi
    if [ "$scan_changed" = 1 ]; then settings put global wifi_scan_always_enabled "$scan" || rc=1; fi
    if [ "$rc" = 0 ]; then echo 'trace_removed=1 preferences_restored=1'; else echo "FAILED rc=$rc (trace removed, Wi-Fi back on)"; fi
    exit "$rc"
}
trap cleanup EXIT
trap 'exit 1' INT TERM HUP
[ "$(id -u)" = 0 ] || { echo 'run as root: su -c sh ...'; exit 1; }
[ "$(getprop ro.product.device)" = lapis ]
[ "$(getprop ro.build.version.incremental)" = OS4.0.11.0.XPPMIXM ]
[ "$(settings get global wifi_on)" = 1 ] || { echo 'turn Wi-Fi on and connect first'; exit 1; }
has_ip || { echo 'connect to your Wi-Fi first'; exit 1; }
test "$(sha256sum /vendor/lib/modules/$module.ko | cut -d' ' -f1)" = 3332b5b3964c5dbadff30d112f34002678d88c634b95e559a6b63bab8418f5a2
echo 'stock_module_verified=1'
mkdir "$inst"
created=1
add() {
    event=$1
    shift
    printf 'p:%s/%s %s:%s\n' "$group" "$event" "$module" "$*" >> "$base/kprobe_events"
    probes="$probes $event"
}
printf '0\n' > "$inst/tracing_on"
printf '4096\n' > "$inst/buffer_size_kb"
printf 'global\n' > "$inst/trace_clock"

# CMD_INFO (x1): eCmdType +0x10, u4TxdLen +0x6c, u4TxpLen +0x70, pucTxd +0x78, pucTxp +0x80.
T='+0x78(%x1)'
hdr="type=+0x10(%x1):u32 cid=+0x24($T):x8 pkt=+0x25($T):u8 mode=+0x26($T):u8 seq=+0x27($T):u8 ext=+0x29($T):x8 txd=+0x6c(%x1):u32 txp=+0x70(%x1):u32"
pay=
i=0
while [ $i -lt 48 ]; do pay="$pay p$i=+$((64 + 4 * i))($T):x32"; i=$((i + 1)); done
add tx "halWpdmaWriteCmd $hdr $pay"
add key "halWpdmaWriteCmd $hdr p0=+64($T):x32 p1=+68($T):x32 p2=+72($T):x32 p3=+76($T):x32"
mg="type=+0x10(%x1):u32 txd=+0x6c(%x1):u32 txp=+0x70(%x1):u32"
i=0
while [ $i -lt 8 ]; do mg="$mg d$i=+$((4 * i))($T):x32"; i=$((i + 1)); done
add mg "halWpdmaWriteCmd $mg fc=+0(+0x80(%x1)):x16 f24=+24(+0x80(%x1)):x32 f28=+28(+0x80(%x1)):x16"
# MSDU_INFO (x1): prPacket +0x18 (skb: data +0xe0, len +0x70), u2FrameLength +0x5c, ucWmmQueSet +0x6a.
D='+0xe0(+0x18(%x1))'
da="len=+0x70(+0x18(%x1)):u32 flen=+0x5c(%x1):u16 wmm=+0x6a(%x1):u8"
i=0
while [ $i -lt 8 ]; do da="$da t$i=+$((4 * i))($D):x32"; i=$((i + 1)); done
add data "halWpdmaWriteMsdu $da"
add sta 'cnmStaRecChangeState st=%x2:u8'
for f in cnmChMngrRequestPrivilege cnmChMngrHandleChEvent authSendAuthFrame assocSendReAssocReqFrame \
         saaFsmRunEventRxAuth saaFsmRunEventRxAssoc nicUpdateBss nicPmIndicateBssConnected \
         wlanoidSetAddKey nicTxProcessTxDoneEvent nicRxProcessDataPacket; do
    add "f_$f" "$f"
done
echo 'type == 0 && pkt == 160 && cid != 7' > "$inst/events/$group/tx/filter"
echo 'type == 0 && pkt == 160 && cid == 7' > "$inst/events/$group/key/filter"
echo 'type == 1' > "$inst/events/$group/mg/filter"
printf '1\n' > "$inst/events/$group/enable"
scan=$(settings get global wifi_scan_always_enabled)
case "$scan" in
  1) scan_changed=1; settings put global wifi_scan_always_enabled 0 ;;
  0|null) ;;
  *) exit 1 ;;
esac
cycle=1
echo 'Wi-Fi off...'
svc wifi disable
for i in $(seq 1 15); do
    [ "$(state)" != up ] && [ "$(settings get global wifi_on)" = 0 ] && break
    sleep 1
done
sleep 2
: > "$inst/trace"
printf '1\n' > "$inst/tracing_on"
printf 'wifi_enable\n' > "$inst/trace_marker"
echo 'Wi-Fi on, waiting for the reconnect (up to 60 s)...'
svc wifi enable
ok=0
for i in $(seq 1 60); do
    if has_ip; then ok=1; break; fi
    sleep 1
done
sleep 5
printf '0\n' > "$inst/tracing_on"
cycle=0
[ "$ok" = 1 ] || echo 'WARNING: no IP within 60 s; saving what was recorded'
{
echo "# Lapis stock Wi-Fi join trace $(date +%F); reconnect_ok=$ok. No SSIDs, addresses or keys."
awk '
function val(k,    i,a) { for(i=1;i<=NF;i++){split($i,a,"=");if(a[1]==k)return a[2]}return "" }
function ts(    i,t) { for(i=1;i<=NF;i++) if($i ~ /^[0-9]+\.[0-9]+:$/) {t=$i;sub(/:$/,"",t);return t+0}return -1 }
function delta(){ return int((ts()-start)*1000+0.5) }
function hex(s,    i,v) { s=tolower(s); sub(/^0x/,"",s); v=0; for(i=1;i<=length(s);i++) v=v*16+index("0123456789abcdef",substr(s,i,1))-1; return v }
function bytes(n,    i,v,k) { for(i=0;i<n;i++){ v=hex(val("p" i)); for(k=0;k<4;k++){ B[4*i+k]=v%256; v=int(v/256) } } }
function zero(a,b,    i) { for(i=a;i<=b;i++) B[i]=0 }
function dump(n,    i,s) { s=""; for(i=0;i<n;i++) s=s sprintf("%02x", B[i]) ((i%4==3)?" ":""); return s }
BEGIN { allow["0x5"]=1; allow["0x6"]=1; allow["0x9"]=1; allow["0xa"]=1; allow["0x11"]=1; allow["0x12"]=1
        allow["0x13"]=1; allow["0x15"]=1; allow["0x16"]=1; allow["0x19"]=1; allow["0x1c"]=1; allow["0x1d"]=1
        allow["0x1f"]=1; allow["0x21"]=1 }
/tracing_mark_write: wifi_enable/ { start=ts(); next }
!start { next }
/: tx:/ {
    c=val("cid"); n=val("txd") - 64; if(n<0) n=0
    line=sprintf("t_ms=%d cmd cid=%s ext=%s mode=%s seq=%s len=%d", delta(), c, val("ext"), val("mode"), val("seq"), n+64)
    if(c in allow) {
        m=(n>192)?192:n; bytes(48)
        if(c=="0x11") zero(4,9)
        if(c=="0x12") zero(3,41)
        if(c=="0x13") zero(2,7)
        line=line " payload=" dump(m)
    }
    print line; cmds++; next
}
/: key:/ {
    bytes(4); zero(4,9)
    printf "t_ms=%d cmd cid=0x7 seq=%s len=%d head16=%s(key material not printed)\n", delta(), val("seq"), val("txd"), dump(16)
    keys++; next
}
/: mg:/ {
    fc=hex(val("fc")); st=int(fc/16)%16; ty=int(fc/4)%4
    s=sprintf("t_ms=%d mgmt type=%d subtype=%d txd_len=%d frame_len=%d txd=", delta(), ty, st, val("txd"), val("txp"))
    for(i=0;i<8;i++) s=s val("d" i) " "
    if(ty==0 && st==11) s=s sprintf("auth_alg_seq=%s status=%s", val("f24"), val("f28"))
    if(ty==0 && (st==0 || st==2)) s=s sprintf("cap_listen=%s", val("f24"))
    print s; mgmt++; next
}
/: data:/ {
    if(++data <= 40) {
        s=sprintf("t_ms=%d data len=%d frame_len=%d wmm=%s txd=", delta(), val("len"), val("flen"), val("wmm"))
        for(i=0;i<8;i++) s=s val("t" i) " "
        print s
    }
    next
}
/: sta:/ { printf "t_ms=%d sta_state=%s\n", delta(), val("st"); next }
/: f_nicRxProcessDataPacket:/ { rxdata++; next }
/: f_nicTxProcessTxDoneEvent:/ { txdone++; next }
/: f_/ { f=$0; sub(/.*: f_/,"",f); sub(/:.*/,"",f); printf "t_ms=%d call %s\n", delta(), f; next }
END { printf "commands=%d key_commands=%d mgmt_frames=%d data_tx=%d data_rx=%d tx_done_events=%d\n", cmds, keys, mgmt, data, rxdata, txdone }
' "$inst/trace"
} > "$out"
tail -n 3 "$out"
echo "saved: $out"

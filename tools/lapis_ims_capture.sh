#!/system/bin/sh
# lapis: read-only capture of what Android's RIL tells the modem to turn on IMS (VoLTE) and Wi-Fi Calling.
# Run on Android as root: su -c sh /sdcard/Download/ims_cap.sh
# It only reads logcat (radio buffer). Nothing is written to the modem. The raw log stays in /data/local/tmp and is
# deleted at the end; only a masked copy goes to Download (numbers of 5+ digits, IPs, MACs, SIP/tel URIs, long hex,
# quoted APN/operator/SSID strings and any SIP message lines are removed).
set -u
OUT=/sdcard/Download/ims_cap.txt
RAW=/data/local/tmp/ims_cap_raw.$$
BOOT=/data/local/tmp/ims_cap_boot.$$

mask() {
	grep -i -E 'AT[<>]|AT\+|\+E[A-Z]{2,}|\+C[A-Z]{2,}|ims|volte|vonr|wfc|vowifi|epdg|iwlan|mipc|pdn|apn|ecfg|ireg|rtm|rmm|ssac|vops|emerg' |
	sed -E \
	    -e '/SIP\/2\.0|INVITE |REGISTER sip|Authorization:|nonce=|WWW-Authenticate/d' \
	    -e 's/mnc[0-9]+\.mcc[0-9]+/mncX.mccY/g' \
	    -e 's/(sips?|tel):[^ ",;>]*/\1:<x>/g' \
	    -e 's/([0-9]{1,3}\.){3}[0-9]{1,3}/a.b.c.d/g' \
	    -e 's/([0-9A-Fa-f]{1,4}:){3,7}[0-9A-Fa-f]{0,4}/<v6-or-mac>/g' \
	    -e 's/[0-9A-Fa-f]{12,}/<hex>/g' \
	    -e 's/[0-9]{5,}/#####/g' \
	    -e 's/([Ss][Ss][Ii][Dd])[=: ]+"?[^ ",]*/\1=<x>/g' \
	    -e 's/\[ApnSetting\] [^,]*, ([0-9]*), ([^,]*), [^,]*/[ApnSetting] <name>, \1, \2, <apn>/g' \
	    -e 's/(apn|urspApn|dnn)([=:])ims([,| ])/\1\2@IMS@\3/g' \
	    -e 's/(apn|urspApn|dnn)([=:])[^,| ]*/\1\2<s>/g' \
	    -e 's/@IMS@/ims/g' \
	    -e 's/([Oo]perator|mOperatorAlpha[A-Za-z]*) *= *[^,]*/\1=<s>/g' \
	    -e '/[Aa][Pp][Nn]|CGDCONT|EAPN|EPDN|CGCONTRDP|COPS|EONS|[Oo]perator|[Ss][Pp][Nn]|[Pp][Ll][Mm][Nn]/{
s/"[iI][mM][sS]"/@IMS@/g
s/"[sS][oO][sS]"/@SOS@/g
s/"[^"]*"/"<s>"/g
s/@IMS@/"ims"/g
s/@SOS@/"sos"/g
}'
}

echo "== lapis IMS capture (read-only) =="
logcat -b radio -v time -d > "$BOOT" 2>/dev/null
logcat -b radio -v time > "$RAW" 2>/dev/null &
LP=$!
echo
echo "Step 1: turn Airplane mode ON, wait 10 seconds, turn it OFF."
echo "        Wait until the 4G/5G icon (and VoLTE/HD if it shows) comes back, about 30 s."
echo "        Then press Enter here."
read x
echo "Step 2 (if you have it): with Wi-Fi connected, go to Settings -> SIM -> Wi-Fi Calling,"
echo "        turn it OFF, wait 10 s, turn it ON, wait 30 s. Then press Enter (or just Enter to skip)."
read x
sleep 2
kill $LP 2>/dev/null
{
	echo "# lapis IMS capture, masked. $(date '+%Y-%m-%d %H:%M')"
	echo "# props:"
	getprop | grep -i -E 'volte|ims|wfc|vowifi|md_auto|mims' | sed -E 's/[0-9]{5,}/#####/g'
	echo "# ===== A: radio log already there (boot) ====="
	mask < "$BOOT"
	echo "# ===== B: during the airplane / Wi-Fi Calling toggles ====="
	mask < "$RAW"
} > "$OUT"
rm -f "$RAW" "$BOOT"
echo
echo "done: $(wc -l < "$OUT") lines in $OUT - send me that file."

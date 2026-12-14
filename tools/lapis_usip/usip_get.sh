#!/system/bin/sh
# lapis: after an ordinary call on ANDROID, copies the modem speech parameters Android just wrote (/dev/usip,
# read only) and the audio HAL's speech log lines (SpeechExtMemUSIP / SpeechDriverNormal / SpeechParser only).
# Run with: su -c sh /sdcard/Download/usip_get.sh
D=/sdcard/Download
cp $D/usipdump /data/local/tmp/usipdump && chmod 755 /data/local/tmp/usipdump || exit 1
/data/local/tmp/usipdump $D/usip.bin || exit 1
logcat -d -v time 2>/dev/null | grep -E "SpeechExtMemUSIP|SpeechExtMemCCCI|SpeechDriverNormal|SpeechParser|SpeechMessengerNormal|configSpeechInfo|writeAllSpeech" \
  | grep -v -E "[0-9]{7,}" > $D/usip_log.txt
echo "lines: $(wc -l < $D/usip_log.txt)"
sha256sum $D/usip.bin
rm -f /data/local/tmp/usipdump
echo "OK: send usip.bin and usip_log.txt"

#!/system/bin/sh
# lapis: runs Android's own speech parameter parser (read only) and saves the blobs the modem expects for calls:
# sph_rcv_v0..6.bin (earpiece) and sph_spk_v0..6.bin (speaker) + the parser's log lines, packed in sph.tar.
# Run with: su -c sh /sdcard/Download/sph_get.sh
D=/sdcard/Download; W=/data/local/tmp/sph
rm -rf $W; mkdir -p $W || exit 1
cp $D/sphgen $W/sphgen && chmod 755 $W/sphgen || exit 1
# 12288 = 0x3000: the parser wants (version >> 12) . ((version >> 8) & 15) = the XML SPH_PARAM_VERSION 3.0
LD_LIBRARY_PATH=/vendor/lib64 $W/sphgen $W 12288 > $W/sphgen.txt 2>&1
echo "exit $?" >> $W/sphgen.txt
logcat -d -v time -s SpeechParser 2>/dev/null | cut -c1-400 > $W/parser_log.txt
cat $W/sphgen.txt
rm -f $W/sphgen
( cd $W && tar cf $D/sph.tar . ) && echo "OK: send sph.tar ($(ls $W | wc -l) files)"
rm -rf $W

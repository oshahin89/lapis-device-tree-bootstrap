# K451-WARM mobile procedure (WARM selected)

Original payload and gzip/four ZIP parts were independently verified.
Current expected boot_a is K451-C
`a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002`.
Use the previously tested [verified direct transition](../mobile-lab/TEST_TO_TEST.md)
scripts. Keep external fastboot host, working cable, unlocked bootloader,
exact stock image and full backup verified before testing. Termux cannot
recover an Android boot failure. Do not touch boot_b.

## Download / reconstruct

Download the full archive or all four private ZIPs into /sdcard/Download.
Full archive: 26974819 bytes, SHA-256
`6999a65fd8de1a5d88f72174a16bdec736996f513eb5bc2d6e51f80f9ee2324b`.
If downloading parts, run this block (requires Termux unzip and gzip).

```bash
cd /sdcard/Download || exit 1
sha256sum -c <<'SUMS' &&
6f3f8cc5b52bfe37754dbeed8c09d8a7e95fa85e53db6d63615d8769e776699c  k451-warm-part-01.zip
1e95fa2bc27277bcb540e6e04912b50a3125a826c307c69ee40bf1254aeb6d58  k451-warm-part-02.zip
75750232921fc09d1d46c5c3fa2c33f09554f874c0c649e4db494415c2295f97  k451-warm-part-03.zip
d88340f50caf076a20735f139517f28133bbc831c4e6b40abb904f08fbc6b8af  k451-warm-part-04.zip
SUMS
for part in 01 02 03 04; do
    unzip -p "k451-warm-part-$part.zip" "k451-warm-a.img.gz.part-$part" || exit 1
done > k451-warm-a.img.gz
```

Verify archive and exact decompressed image, regardless of download route.

```bash
cd /sdcard/Download || exit 1
mkdir -p /sdcard/Download/LapisLab/images
test "$(stat -c %s k451-warm-a.img.gz)" = 26974819 &&
printf '%s  %s\n' 6999a65fd8de1a5d88f72174a16bdec736996f513eb5bc2d6e51f80f9ee2324b k451-warm-a.img.gz | sha256sum -c - &&
gzip -t k451-warm-a.img.gz &&
gzip -dc k451-warm-a.img.gz > /sdcard/Download/LapisLab/images/k451-warm-a.img &&
test "$(stat -c %s /sdcard/Download/LapisLab/images/k451-warm-a.img)" = 67108864 &&
printf '%s  %s\n' 39af723704d6e5b9a1e1c8dca8a1c613ca56e72d049824fdad2db0b034458ad7 /sdcard/Download/LapisLab/images/k451-warm-a.img | sha256sum -c -
```

## Device check and dry run

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002 /sdcard/Download/LapisLab/images/k451-warm-a.img 39af723704d6e5b9a1e1c8dca8a1c613ca56e72d049824fdad2db0b034458ad7'
```

After all checks pass, paste this interactive write **alone** and confirm
the script's exact prompt.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002 /sdcard/Download/LapisLab/images/k451-warm-a.img 39af723704d6e5b9a1e1c8dca8a1c613ca56e72d049824fdad2db0b034458ad7'
```

Before manual reboot, independently verify the complete partition.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 39af723704d6e5b9a1e1c8dca8a1c613ca56e72d049824fdad2db0b034458ad7 | /system/bin/sha256sum -c -'
```

## Observation

Only after independent readback passes, reboot manually and choose iOS with Volume Up at the existing prompt. WARM, with the same C binaries. This preserves whatever state currently exists. It cannot guarantee that a previous save succeeded.
Time from first Lock Screen. Record logo and Lock Screen times separately. If black, time from logo disappearance and avoid blind actions. Keep lighting matched and note actual gestures, flicker, brightness and whether frames visibly change. Allow for fresh compilation.

- 0–25s: leave Lock Screen untouched, note appearance/brightness.
- 30–55s: unlock, note whether visible frame changes.
- 60–85s: Home screen swipes left/right, twice.
- 90–115s: open Settings, scroll a little.
- 120–145s: return Home, swipe again.
- 150–175s: open Control Center, close it.
- 180–195s: return Android manually and collect immediately.


Collect immediately on Android before the next experiment.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K451-WARM'
```

Send the original SWEETLOG privately with its SHA-256 and timings. Require successful initialization, empty active directories, ordered graphics startup, initial misses and fresh compilations for any COLD claim. WARM is a separate control. No routine stock restore between verified tests. For explicit recovery from this exact image only, paste the following interactive command alone.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 39af723704d6e5b9a1e1c8dca8a1c613ca56e72d049824fdad2db0b034458ad7'
```

Confirm restore prompt separately, then independently verify stock.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
```

If a write fails, script attempts verified stock rollback. Never reboot
after an unverified readback. Independent fastboot recovery: use the
verified stock boot image for this exact ROM, bootloader unlocked and
working fastboot host, verify device/slot, then flash boot_a only and
verify Android starts. See mobile-lab README.

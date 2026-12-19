# K451-C mobile procedure (COLD requested)

Original payload and gzip/four ZIP parts were independently verified.
Current expected boot_a is K450 Active
`95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16`.
Use the previously tested [verified direct transition](../mobile-lab/TEST_TO_TEST.md)
scripts. Keep external fastboot host, working cable, unlocked bootloader,
exact stock image and full backup verified before testing. Termux cannot
recover an Android boot failure. Do not touch boot_b.

## Download / reconstruct

Download the full archive or all four private ZIPs into /sdcard/Download.
Full archive: 26974823 bytes, SHA-256
`38ec3666c9cfd94e7304cbac95e65d7c5d2d04a1757a6d5ed855d1e68d0eb8e7`.
If downloading parts, run this block (requires Termux unzip and gzip).

```bash
cd /sdcard/Download || exit 1
sha256sum -c <<'SUMS' &&
260b0520b5b1781509158a347d6175b72d4d4ca9935562dafe95a1b35a4e94f3  k451-c-part-01.zip
d6986da56d87299262f38bcd8ab41843c59204aecabf20fa56783c2bae7c20ed  k451-c-part-02.zip
da279459576dcf6979d41deb53cc475d51f4526704cd3d4d4223c1c543107d8c  k451-c-part-03.zip
7677bc590910b9aaa8263ff63e74970461d0039ce55a64dd6ddbac394151cdb0  k451-c-part-04.zip
SUMS
for part in 01 02 03 04; do
    unzip -p "k451-c-part-$part.zip" "k451-c-a.img.gz.part-$part" || exit 1
done > k451-c-a.img.gz
```

Verify archive and exact decompressed image, regardless of download route.

```bash
cd /sdcard/Download || exit 1
mkdir -p /sdcard/Download/LapisLab/images
test "$(stat -c %s k451-c-a.img.gz)" = 26974823 &&
printf '%s  %s\n' 38ec3666c9cfd94e7304cbac95e65d7c5d2d04a1757a6d5ed855d1e68d0eb8e7 k451-c-a.img.gz | sha256sum -c - &&
gzip -t k451-c-a.img.gz &&
gzip -dc k451-c-a.img.gz > /sdcard/Download/LapisLab/images/k451-c-a.img &&
test "$(stat -c %s /sdcard/Download/LapisLab/images/k451-c-a.img)" = 67108864 &&
printf '%s  %s\n' a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002 /sdcard/Download/LapisLab/images/k451-c-a.img | sha256sum -c -
```

## Device check and dry run

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16 /sdcard/Download/LapisLab/images/k451-c-a.img a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002'
```

After all checks pass, paste this interactive write **alone** and confirm
the script's exact prompt.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16 /sdcard/Download/LapisLab/images/k451-c-a.img a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002'
```

Before manual reboot, independently verify the complete partition.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002 | /system/bin/sha256sum -c -'
```

## Observation

Only after independent readback passes, reboot manually and choose iOS with Volume Up at the existing prompt. COLD requested with the existing storage guard. Record COUNT, VM, budget flags and receipt even when rejected.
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
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K451-C'
```

Send the original SWEETLOG privately with its SHA-256 and timings. Require successful initialization, empty active directories, ordered graphics startup, initial misses and fresh compilations for any COLD claim. WARM is a separate control. No routine stock restore between verified tests. For explicit recovery from this exact image only, paste the following interactive command alone.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002'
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

# K452-I mobile procedure (COLD requested)

Original payload and gzip/four ZIP parts were independently verified.
Current expected boot_a is K451-I
`15905ec0e0e6cf2b44d88b5fab8ecc8e0524871fdff98479be95b6e20747e69b`.
Use the previously tested [verified direct transition](../mobile-lab/TEST_TO_TEST.md)
scripts. Keep external fastboot host, working cable, unlocked bootloader,
exact stock image and full backup verified before testing. Termux cannot
recover an Android boot failure. Do not touch boot_b.

## Download / reconstruct

Download the full archive or all four private ZIPs into /sdcard/Download.
Full archive: 26976866 bytes, SHA-256
`4737fb849aca45a5b8dc81cb2d0a8940f99f743f41121ee314195becc8313677`.
If downloading parts, run this block (requires Termux unzip and gzip).

```bash
cd /sdcard/Download || exit 1
sha256sum -c <<'SUMS' &&
002c97d99ec61c4a1bc19d3bcd2745cec39094a47fefa1d4f955cd4892f1dfb0  k452-i-part-01.zip
53710028cfdc246f9dbe0e845b6eb76d2900a5218f9c449e86b5a54a4a4d5bb6  k452-i-part-02.zip
71eb4225aa608b49ee2781b7161badb90e6082eaae516a9d98d92e323e2bd29d  k452-i-part-03.zip
d5c99ba944fbb0e2013e43599e593231f8c082b9d711fdd7cc1c996b7ba29336  k452-i-part-04.zip
SUMS
for part in 01 02 03 04; do
    unzip -p "k452-i-part-$part.zip" "k452-i-a.img.gz.part-$part" || exit 1
done > k452-i-a.img.gz
```

Verify archive and exact decompressed image, regardless of download route.

```bash
cd /sdcard/Download || exit 1
mkdir -p /sdcard/Download/LapisLab/images
test "$(stat -c %s k452-i-a.img.gz)" = 26976866 &&
printf '%s  %s\n' 4737fb849aca45a5b8dc81cb2d0a8940f99f743f41121ee314195becc8313677 k452-i-a.img.gz | sha256sum -c - &&
gzip -t k452-i-a.img.gz &&
gzip -dc k452-i-a.img.gz > /sdcard/Download/LapisLab/images/k452-i-a.img &&
test "$(stat -c %s /sdcard/Download/LapisLab/images/k452-i-a.img)" = 67108864 &&
printf '%s  %s\n' 05cc3adefa5971f77afafbaba24f73386aabad85a9fb97333460930b359b95e0 /sdcard/Download/LapisLab/images/k452-i-a.img | sha256sum -c -
```

## Device check and dry run

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 15905ec0e0e6cf2b44d88b5fab8ecc8e0524871fdff98479be95b6e20747e69b | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 15905ec0e0e6cf2b44d88b5fab8ecc8e0524871fdff98479be95b6e20747e69b /sdcard/Download/LapisLab/images/k452-i-a.img 05cc3adefa5971f77afafbaba24f73386aabad85a9fb97333460930b359b95e0'
```

After all checks pass, paste this interactive write **alone** and confirm
the script's exact prompt.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 15905ec0e0e6cf2b44d88b5fab8ecc8e0524871fdff98479be95b6e20747e69b /sdcard/Download/LapisLab/images/k452-i-a.img 05cc3adefa5971f77afafbaba24f73386aabad85a9fb97333460930b359b95e0'
```

Before manual reboot, independently verify the complete partition.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 05cc3adefa5971f77afafbaba24f73386aabad85a9fb97333460930b359b95e0 | /system/bin/sha256sum -c -'
```

## Observation

Only after independent readback passes, reboot manually and choose iOS with Volume Up at the existing prompt. COLD requested under the original fail-closed storage guard. Isolated shifted timeline with K451-I kernel.
Time from first Lock Screen. Record logo and Lock Screen times separately. If black, time from logo disappearance and avoid blind actions. Keep lighting matched and note actual gestures, flicker, brightness and whether frames visibly change. Allow for fresh compilation.

Leave untouched for 180 seconds after the first Lock Screen. Record any crash, brightness change or flicker. Then return manually to Android. Check eight child outcomes, ten runs, stale skips, requests, IRQ confirmations and fault records.

Collect immediately on Android before the next experiment.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K452-I'
```

Send the original SWEETLOG privately with its SHA-256 and timings. Require successful initialization, empty active directories, ordered graphics startup, initial misses and fresh compilations for any COLD claim. WARM is a separate control. No routine stock restore between verified tests. For explicit recovery from this exact image only, paste the following interactive command alone.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 05cc3adefa5971f77afafbaba24f73386aabad85a9fb97333460930b359b95e0'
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

# K452-O mobile procedure (COLD requested)

Original payload and gzip/four ZIP parts were independently verified.
Current expected boot_a is K452-I
`05cc3adefa5971f77afafbaba24f73386aabad85a9fb97333460930b359b95e0`.
Use the previously tested [verified direct transition](../mobile-lab/TEST_TO_TEST.md)
scripts. Keep external fastboot host, working cable, unlocked bootloader,
exact stock image and full backup verified before testing. Termux cannot
recover an Android boot failure. Do not touch boot_b.

## Download / reconstruct

Download the full archive or all four private ZIPs into /sdcard/Download.
Full archive: 26983217 bytes, SHA-256
`56d1b436dd46e91a7563b0bbc7deebd9b7f8e78ddcaff2edc3ea746d8e42c42f`.
If downloading parts, run this block (requires Termux unzip and gzip).

```bash
cd /sdcard/Download || exit 1
sha256sum -c <<'SUMS' &&
9baf91241995c477a13adb26de00e04e3d4511c6606158df14c830f3c26b2224  k452-o-part-01.zip
b5f09cdf591425a492322cf8d8bcc1ed3e5cd3864055059b59b62f606f1c33d7  k452-o-part-02.zip
eb722b856a84640f3beaa3da479b94faadff8ad69b3c2d32fba033f5023e4e45  k452-o-part-03.zip
7d5c26f0aea5f40522158acb899d6ae34f0a9544c09ade5ad8b69dc2bb36dacb  k452-o-part-04.zip
SUMS
for part in 01 02 03 04; do
    unzip -p "k452-o-part-$part.zip" "k452-o-a.img.gz.part-$part" || exit 1
done > k452-o-a.img.gz
```

Verify archive and exact decompressed image, regardless of download route.

```bash
cd /sdcard/Download || exit 1
mkdir -p /sdcard/Download/LapisLab/images
test "$(stat -c %s k452-o-a.img.gz)" = 26983217 &&
printf '%s  %s\n' 56d1b436dd46e91a7563b0bbc7deebd9b7f8e78ddcaff2edc3ea746d8e42c42f k452-o-a.img.gz | sha256sum -c - &&
gzip -t k452-o-a.img.gz &&
gzip -dc k452-o-a.img.gz > /sdcard/Download/LapisLab/images/k452-o-a.img &&
test "$(stat -c %s /sdcard/Download/LapisLab/images/k452-o-a.img)" = 67108864 &&
printf '%s  %s\n' aca30222fd4a2390a81bdd9f2f268a2eb5844f530b960068a9bf79065983d890 /sdcard/Download/LapisLab/images/k452-o-a.img | sha256sum -c -
```

## Device check and dry run

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 05cc3adefa5971f77afafbaba24f73386aabad85a9fb97333460930b359b95e0 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 05cc3adefa5971f77afafbaba24f73386aabad85a9fb97333460930b359b95e0 /sdcard/Download/LapisLab/images/k452-o-a.img aca30222fd4a2390a81bdd9f2f268a2eb5844f530b960068a9bf79065983d890'
```

After all checks pass, paste this interactive write **alone** and confirm
the script's exact prompt.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 05cc3adefa5971f77afafbaba24f73386aabad85a9fb97333460930b359b95e0 /sdcard/Download/LapisLab/images/k452-o-a.img aca30222fd4a2390a81bdd9f2f268a2eb5844f530b960068a9bf79065983d890'
```

Before manual reboot, independently verify the complete partition.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" aca30222fd4a2390a81bdd9f2f268a2eb5844f530b960068a9bf79065983d890 | /system/bin/sha256sum -c -'
```

## Observation

Only after independent readback passes, reboot manually and choose iOS with Volume Up at the existing prompt. COLD requested under the original fail-closed storage guard. Original timeline with observer interventions. Check calibrated sample, second read, backing and no-draw controls.
Time from first Lock Screen. Record logo and Lock Screen times separately. If black, time from logo disappearance and avoid blind actions. Keep lighting matched and note actual gestures, flicker, brightness and whether frames visibly change. Allow for fresh compilation.

Leave untouched for 180 seconds after the first Lock Screen. Record any crash, brightness change or flicker. Then return manually to Android. Check eight child outcomes, ten runs, stale skips, requests, IRQ confirmations and fault records.

Collect immediately on Android before the next experiment.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K452-O'
```

Send the original SWEETLOG privately with its SHA-256 and timings. Require successful initialization, empty active directories, ordered graphics startup, initial misses and fresh compilations for any COLD claim. WARM is a separate control. No routine stock restore between verified tests. For explicit recovery from this exact image only, paste the following interactive command alone.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh aca30222fd4a2390a81bdd9f2f268a2eb5844f530b960068a9bf79065983d890'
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

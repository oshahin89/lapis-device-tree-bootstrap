# K451-I mobile procedure (COLD requested)

Original payload and gzip/four ZIP parts were independently verified.
Current expected boot_a is K451-L
`96efe29d5cdf4c3c3dc3e889ccb3284e8666f10081aa191d49488e4d3beab13f`.
Use the previously tested [verified direct transition](../mobile-lab/TEST_TO_TEST.md)
scripts. Keep external fastboot host, working cable, unlocked bootloader,
exact stock image and full backup verified before testing. Termux cannot
recover an Android boot failure. Do not touch boot_b.

## Download / reconstruct

Download the full archive or all four private ZIPs into /sdcard/Download.
Full archive: 26976807 bytes, SHA-256
`ce209ad3dfa5525d36a5a181776a5f17670102a4428163f9303f9647a5ba7679`.
If downloading parts, run this block (requires Termux unzip and gzip).

```bash
cd /sdcard/Download || exit 1
sha256sum -c <<'SUMS' &&
7b90de25b5e7a9931690c81505802436880cff22a84e09ef3130f620ab623e8d  k451-i-part-01.zip
351e08f6d0747641de3fbcc93eea23f91ba1b0012dc7996d6ea5895e8c69137c  k451-i-part-02.zip
0e5a1ac48ef13540d68a1547fb5ce980aeb95649166edaf60ce6b839726945a9  k451-i-part-03.zip
fde20e0c430eb28dd1d8511d813d6fbe6b195109b82e84e6081172c15ad1c289  k451-i-part-04.zip
SUMS
for part in 01 02 03 04; do
    unzip -p "k451-i-part-$part.zip" "k451-i-a.img.gz.part-$part" || exit 1
done > k451-i-a.img.gz
```

Verify archive and exact decompressed image, regardless of download route.

```bash
cd /sdcard/Download || exit 1
mkdir -p /sdcard/Download/LapisLab/images
test "$(stat -c %s k451-i-a.img.gz)" = 26976807 &&
printf '%s  %s\n' ce209ad3dfa5525d36a5a181776a5f17670102a4428163f9303f9647a5ba7679 k451-i-a.img.gz | sha256sum -c - &&
gzip -t k451-i-a.img.gz &&
gzip -dc k451-i-a.img.gz > /sdcard/Download/LapisLab/images/k451-i-a.img &&
test "$(stat -c %s /sdcard/Download/LapisLab/images/k451-i-a.img)" = 67108864 &&
printf '%s  %s\n' 15905ec0e0e6cf2b44d88b5fab8ecc8e0524871fdff98479be95b6e20747e69b /sdcard/Download/LapisLab/images/k451-i-a.img | sha256sum -c -
```

## Device check and dry run

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 96efe29d5cdf4c3c3dc3e889ccb3284e8666f10081aa191d49488e4d3beab13f | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 96efe29d5cdf4c3c3dc3e889ccb3284e8666f10081aa191d49488e4d3beab13f /sdcard/Download/LapisLab/images/k451-i-a.img 15905ec0e0e6cf2b44d88b5fab8ecc8e0524871fdff98479be95b6e20747e69b'
```

After all checks pass, paste this interactive write **alone** and confirm
the script's exact prompt.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 96efe29d5cdf4c3c3dc3e889ccb3284e8666f10081aa191d49488e4d3beab13f /sdcard/Download/LapisLab/images/k451-i-a.img 15905ec0e0e6cf2b44d88b5fab8ecc8e0524871fdff98479be95b6e20747e69b'
```

Before manual reboot, independently verify the complete partition.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 15905ec0e0e6cf2b44d88b5fab8ecc8e0524871fdff98479be95b6e20747e69b | /system/bin/sha256sum -c -'
```

## Observation

Only after independent readback passes, reboot manually and choose iOS with Volume Up at the existing prompt. COLD requested. This is the only candidate kernel.
Time from first Lock Screen. Record logo and Lock Screen times separately. If black, time from logo disappearance and avoid blind actions. Keep lighting matched and note actual gestures, flicker, brightness and whether frames visibly change. Allow for fresh compilation.

Leave untouched for 180 seconds after the first Lock Screen. Record any crash, brightness change or flicker. Then return manually to Android. Check eight child outcomes, ten runs, stale skips, requests, IRQ confirmations and fault records.

Collect immediately on Android before the next experiment.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K451-I'
```

Send the original SWEETLOG privately with its SHA-256 and timings. Require successful initialization, empty active directories, ordered graphics startup, initial misses and fresh compilations for any COLD claim. WARM is a separate control. No routine stock restore between verified tests. For explicit recovery from this exact image only, paste the following interactive command alone.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 15905ec0e0e6cf2b44d88b5fab8ecc8e0524871fdff98479be95b6e20747e69b'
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

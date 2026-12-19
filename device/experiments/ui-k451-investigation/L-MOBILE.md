# K451-L mobile procedure (COLD requested)

Original payload and gzip/four ZIP parts were independently verified.
Current expected boot_a is K451-C
`a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002`.
Use the previously tested [verified direct transition](../mobile-lab/TEST_TO_TEST.md)
scripts. Keep external fastboot host, working cable, unlocked bootloader,
exact stock image and full backup verified before testing. Termux cannot
recover an Android boot failure. Do not touch boot_b.

## Download / reconstruct

Download the full archive or all four private ZIPs into /sdcard/Download.
Full archive: 26987021 bytes, SHA-256
`d420ed82f109c5a35e25c67661f734f993313ce4bf98f2344caa27a04f11d638`.
If downloading parts, run this block (requires Termux unzip and gzip).

```bash
cd /sdcard/Download || exit 1
sha256sum -c <<'SUMS' &&
ab821d58a9b18fbf9f859e6082cbb597d5ae419cd17b45055d82281ca8300ce4  k451-l-part-01.zip
7cfd1a721bda6e0bbdfc9d8c3b118723c639c4a4d0b20a529e1063316080d8e3  k451-l-part-02.zip
99e3104982df0f3d8db5760b19b9a9810bed1af230a17bc278020f872984c274  k451-l-part-03.zip
21a998a0a00d1f4a4536c98c4607dd43a0ff0a4ae6e959d24ce54b8152430d71  k451-l-part-04.zip
SUMS
for part in 01 02 03 04; do
    unzip -p "k451-l-part-$part.zip" "k451-l-a.img.gz.part-$part" || exit 1
done > k451-l-a.img.gz
```

Verify archive and exact decompressed image, regardless of download route.

```bash
cd /sdcard/Download || exit 1
mkdir -p /sdcard/Download/LapisLab/images
test "$(stat -c %s k451-l-a.img.gz)" = 26987021 &&
printf '%s  %s\n' d420ed82f109c5a35e25c67661f734f993313ce4bf98f2344caa27a04f11d638 k451-l-a.img.gz | sha256sum -c - &&
gzip -t k451-l-a.img.gz &&
gzip -dc k451-l-a.img.gz > /sdcard/Download/LapisLab/images/k451-l-a.img &&
test "$(stat -c %s /sdcard/Download/LapisLab/images/k451-l-a.img)" = 67108864 &&
printf '%s  %s\n' 96efe29d5cdf4c3c3dc3e889ccb3284e8666f10081aa191d49488e4d3beab13f /sdcard/Download/LapisLab/images/k451-l-a.img | sha256sum -c -
```

## From C only

Skip to the alternative below if WARM is installed.

## Device check and dry run

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002 /sdcard/Download/LapisLab/images/k451-l-a.img 96efe29d5cdf4c3c3dc3e889ccb3284e8666f10081aa191d49488e4d3beab13f'
```

After all checks pass, paste this interactive write **alone** and confirm
the script's exact prompt.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 a7109de09b3d3dec567d73a97af3dfc43d2e630f775a7dd7e291c2c56e8e7002 /sdcard/Download/LapisLab/images/k451-l-a.img 96efe29d5cdf4c3c3dc3e889ccb3284e8666f10081aa191d49488e4d3beab13f'
```

## Alternative from WARM only

Skip if you already flashed L. Never run both routes.

## Device check and dry run

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 39af723704d6e5b9a1e1c8dca8a1c613ca56e72d049824fdad2db0b034458ad7 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 39af723704d6e5b9a1e1c8dca8a1c613ca56e72d049824fdad2db0b034458ad7 /sdcard/Download/LapisLab/images/k451-l-a.img 96efe29d5cdf4c3c3dc3e889ccb3284e8666f10081aa191d49488e4d3beab13f'
```

After all checks pass, paste this interactive write **alone** and confirm
the script's exact prompt.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 39af723704d6e5b9a1e1c8dca8a1c613ca56e72d049824fdad2db0b034458ad7 /sdcard/Download/LapisLab/images/k451-l-a.img 96efe29d5cdf4c3c3dc3e889ccb3284e8666f10081aa191d49488e4d3beab13f'
```

## Common readback

Before manual reboot, independently verify the complete partition.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 96efe29d5cdf4c3c3dc3e889ccb3284e8666f10081aa191d49488e4d3beab13f | /system/bin/sha256sum -c -'
```

## Observation

Only after independent readback passes, reboot manually and choose iOS with Volume Up at the existing prompt. COLD requested. Intrusive transfers and sample-count queries can alter submission order and timing.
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
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K451-L'
```

Send the original SWEETLOG privately with its SHA-256 and timings. Require successful initialization, empty active directories, ordered graphics startup, initial misses and fresh compilations for any COLD claim. WARM is a separate control. No routine stock restore between verified tests. For explicit recovery from this exact image only, paste the following interactive command alone.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 96efe29d5cdf4c3c3dc3e889ccb3284e8666f10081aa191d49488e4d3beab13f'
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

# K450 Passive mobile procedure (COLD requested)

Original payload and gzip/four ZIP parts were independently verified.
Current expected boot_a is K450 Isolated
`1ac8a90fc6e27231e048cf18012120144e4c3c7ac4c949c204234651fff72eee`.
Use the previously tested [verified direct transition](../mobile-lab/TEST_TO_TEST.md)
scripts. Keep external fastboot host, working cable, unlocked bootloader,
exact stock image and full backup verified before testing. Termux cannot
recover an Android boot failure. Do not touch boot_b.

## Download / reconstruct

Download the full archive or all four private ZIPs into /sdcard/Download.
Full archive: 26968640 bytes, SHA-256
`4572c640dce4d68e5a01a05d598cc8d667d52e2d403c8c440efee2c70315e07c`.
If downloading parts, run this block (requires Termux unzip and gzip).

```bash
cd /sdcard/Download
sha256sum -c <<'SUMS' &&
2f3e47be1eed8e4b63ac884660a3b4d6dec11d4b8c586a809bf9da3e090325ae  k450-passive-part-01.zip
c86fb547fdba33ebcaac75b7456c14960d2dce723c0940fe9303384e95fc318c  k450-passive-part-02.zip
52b7744c409730263f9fdd2e077c3a67d5649b6285ee762a456f23dbb628549f  k450-passive-part-03.zip
75b274ad368957f95b4fdb10777fa1a69427d552b615e4123d4aa70adbecee4e  k450-passive-part-04.zip
SUMS
for part in 01 02 03 04; do
    unzip -p "k450-passive-part-$part.zip" "k450-passive-a.img.gz.part-$part" || exit 1
done > k450-passive-a.img.gz
```

Verify archive and exact decompressed image, regardless of download route.

```bash
cd /sdcard/Download
mkdir -p /sdcard/Download/LapisLab/images
test "$(stat -c %s k450-passive-a.img.gz)" = 26968640 &&
printf '%s  %s\n' 4572c640dce4d68e5a01a05d598cc8d667d52e2d403c8c440efee2c70315e07c k450-passive-a.img.gz | sha256sum -c - &&
gzip -t k450-passive-a.img.gz &&
gzip -dc k450-passive-a.img.gz > /sdcard/Download/LapisLab/images/k450-passive-a.img &&
test "$(stat -c %s /sdcard/Download/LapisLab/images/k450-passive-a.img)" = 67108864 &&
printf '%s  %s\n' aca20f609f2380864980bc0a5cd1a07d8331817a5cd6da79ac495e2ecd1ee675 /sdcard/Download/LapisLab/images/k450-passive-a.img | sha256sum -c -
```

## Device check and dry run

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 1ac8a90fc6e27231e048cf18012120144e4c3c7ac4c949c204234651fff72eee | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 1ac8a90fc6e27231e048cf18012120144e4c3c7ac4c949c204234651fff72eee /sdcard/Download/LapisLab/images/k450-passive-a.img aca20f609f2380864980bc0a5cd1a07d8331817a5cd6da79ac495e2ecd1ee675'
```

After all checks pass, paste this interactive write **alone** and confirm
the script's exact prompt.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 1ac8a90fc6e27231e048cf18012120144e4c3c7ac4c949c204234651fff72eee /sdcard/Download/LapisLab/images/k450-passive-a.img aca20f609f2380864980bc0a5cd1a07d8331817a5cd6da79ac495e2ecd1ee675'
```

Before manual reboot, independently verify the complete partition.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" aca20f609f2380864980bc0a5cd1a07d8331817a5cd6da79ac495e2ecd1ee675 | /system/bin/sha256sum -c -'
```

## Observation

This image requests COLD automatically before launchd. No autonomous
fixture sweep or active GPU transfers. Six relative 30-second windows
start at the first qualifying compositor command. Note actual time of
first Lock Screen, Apple logo and any dip/flicker. Relative to first
Lock Screen, follow this schedule as closely as possible:

- 0–25s: leave Lock Screen untouched, note appearance/brightness.
- 30–55s: unlock, note whether visible frame changes.
- 60–85s: Home screen swipes left/right, twice.
- 90–115s: open Settings, scroll a little.
- 120–145s: return Home, swipe again.
- 150–175s: open Control Center, close it.
- 180–195s: return Android manually and collect immediately.

If an interface remains black or stale, perform known gestures only if
comfortable and report what was actually observed. Cold compilation
may shift the epoch relative to the visible Lock Screen; the capture
retains actual selection and touch timestamps. If a future warm test
is intended, allow a normal successful var_store save (300s after
launchd), otherwise collect promptly to preserve relevant ring contents.
The old allocator is used, as in K449 Late. No hardware cold result yet.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K450-PASSIVE'
```

Send SWEETLOG and observed behavior. Check retained slots 18–24:
COLD_READY with files=0/0, graphics/first persistent lookup after init
end, actual native/NIR misses and compiles, no NOT_VERIFIED_COLD or
pipeline mirror fallback. Hardware verification is pending.
Leave K450 Passive installed if successful for the next verified
direct transition. To explicitly restore stock when needed:

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh aca20f609f2380864980bc0a5cd1a07d8331817a5cd6da79ac495e2ecd1ee675'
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

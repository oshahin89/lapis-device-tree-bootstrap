# K450 Active mobile procedure (COLD requested)

Original payload and gzip/four ZIP parts were independently verified.
Current expected boot_a is K450 Passive
`aca20f609f2380864980bc0a5cd1a07d8331817a5cd6da79ac495e2ecd1ee675`.
Use the previously tested [verified direct transition](../mobile-lab/TEST_TO_TEST.md)
scripts. Keep external fastboot host, working cable, unlocked bootloader,
exact stock image and full backup verified before testing. Termux cannot
recover an Android boot failure. Do not touch boot_b.

## Download / reconstruct

Download the full archive or all four private ZIPs into /sdcard/Download.
Full archive: 26974107 bytes, SHA-256
`df3eed49fafdd1bad208a1e34d78c3c4ab29fb7e3ad43285df2299c7d9ed7ee3`.
If downloading parts, run this block (requires Termux unzip and gzip).

```bash
cd /sdcard/Download
sha256sum -c <<'SUMS' &&
19ba43b5fb093f8822176d0e104afccde75f0590e170d1d2de67217028091d3f  k450-active-part-01.zip
d6dab26fa01f949261da458121ef2f23bd30fe668153e318bd3bfa076f1effd7  k450-active-part-02.zip
4efa1cd1af2f17d591960308f7201e3a71cde67ab0e4bfdefa70cfe4318c493d  k450-active-part-03.zip
1acd88a2b83cbcab241c7093d809c2baa468b0433e88ab1b28f314ac0c71e81f  k450-active-part-04.zip
SUMS
for part in 01 02 03 04; do
    unzip -p "k450-active-part-$part.zip" "k450-active-a.img.gz.part-$part" || exit 1
done > k450-active-a.img.gz
```

Verify archive and exact decompressed image, regardless of download route.

```bash
cd /sdcard/Download
mkdir -p /sdcard/Download/LapisLab/images
test "$(stat -c %s k450-active-a.img.gz)" = 26974107 &&
printf '%s  %s\n' df3eed49fafdd1bad208a1e34d78c3c4ab29fb7e3ad43285df2299c7d9ed7ee3 k450-active-a.img.gz | sha256sum -c - &&
gzip -t k450-active-a.img.gz &&
gzip -dc k450-active-a.img.gz > /sdcard/Download/LapisLab/images/k450-active-a.img &&
test "$(stat -c %s /sdcard/Download/LapisLab/images/k450-active-a.img)" = 67108864 &&
printf '%s  %s\n' 95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16 /sdcard/Download/LapisLab/images/k450-active-a.img | sha256sum -c -
```

## Device check and dry run

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" aca20f609f2380864980bc0a5cd1a07d8331817a5cd6da79ac495e2ecd1ee675 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 aca20f609f2380864980bc0a5cd1a07d8331817a5cd6da79ac495e2ecd1ee675 /sdcard/Download/LapisLab/images/k450-active-a.img 95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16'
```

After all checks pass, paste this interactive write **alone** and confirm
the script's exact prompt.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 aca20f609f2380864980bc0a5cd1a07d8331817a5cd6da79ac495e2ecd1ee675 /sdcard/Download/LapisLab/images/k450-active-a.img 95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16'
```

Before manual reboot, independently verify the complete partition.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16 | /system/bin/sha256sum -c -'
```

## Observation

This image requests COLD automatically before launchd. No autonomous
fixture sweep. One separately identified Isrc-to-Ccl chain may trigger
readbacks after the first phase; these can add resolves, submissions and waits. Six relative 30-second windows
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
The old allocator is used, as in K449 Active. Record if the physical
display becomes black or changes near the targeted readback. Do not
assume zero content is incorrect. No hardware cold result yet.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K450-ACTIVE'
```

Send SWEETLOG and observed behavior. Check retained slots 18–24:
COLD_READY with files=0/0, graphics/first persistent lookup after init
end, actual native/NIR misses and compiles, no NOT_VERIFIED_COLD or
pipeline mirror fallback. Hardware verification is pending.
Leave K450 Active installed if successful for the next verified
direct transition. To explicitly restore stock when needed:

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16'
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

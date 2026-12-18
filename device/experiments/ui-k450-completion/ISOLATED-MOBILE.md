# K450 Isolated mobile procedure (COLD requested)

Original payload and gzip/four ZIP parts were independently verified.
Current expected boot_a is K449 Allocator
`851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934`.
Use the previously tested [verified direct transition](../mobile-lab/TEST_TO_TEST.md)
scripts. Keep external fastboot host, working cable, unlocked bootloader,
exact stock image and full backup verified before testing. Termux cannot
recover an Android boot failure. Do not touch boot_b.

## Download / reconstruct

Download the full archive or all four private ZIPs into /sdcard/Download.
Full archive: 26969172 bytes, SHA-256
`66c000f85660d1a5f35ce6348ce22c6da13e441daadd199a040b8e974afed657`.
If downloading parts, run this block (requires Termux unzip and gzip).

```bash
cd /sdcard/Download
sha256sum -c <<'SUMS' &&
7da683ebc2bef8c68a3f38398408cdbe95a297f87f9f2efccac88d076768302a  k450-isolated-part-01.zip
4ed372eea0fec0fc3bcabafe16cbddc5302efeab7152c97efb2d0471e17af1a6  k450-isolated-part-02.zip
9872cd7e89e97ba67ca444cbd706c0965b1ea3a6db060a1373a2ab44ad06f0e9  k450-isolated-part-03.zip
67c1ca1f432ef2d7218ef15b0c0b74ad654d611663c7e98f379e2b4cbba716a2  k450-isolated-part-04.zip
SUMS
for part in 01 02 03 04; do
    unzip -p "k450-isolated-part-$part.zip" "k450-isolated-a.img.gz.part-$part" || exit 1
done > k450-isolated-a.img.gz
```

Verify archive and exact decompressed image, regardless of download route.

```bash
cd /sdcard/Download
mkdir -p /sdcard/Download/LapisLab/images
test "$(stat -c %s k450-isolated-a.img.gz)" = 26969172 &&
printf '%s  %s\n' 66c000f85660d1a5f35ce6348ce22c6da13e441daadd199a040b8e974afed657 k450-isolated-a.img.gz | sha256sum -c - &&
gzip -t k450-isolated-a.img.gz &&
gzip -dc k450-isolated-a.img.gz > /sdcard/Download/LapisLab/images/k450-isolated-a.img &&
test "$(stat -c %s /sdcard/Download/LapisLab/images/k450-isolated-a.img)" = 67108864 &&
printf '%s  %s\n' 1ac8a90fc6e27231e048cf18012120144e4c3c7ac4c949c204234651fff72eee /sdcard/Download/LapisLab/images/k450-isolated-a.img | sha256sum -c -
```

## Device check and dry run

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934 /sdcard/Download/LapisLab/images/k450-isolated-a.img 1ac8a90fc6e27231e048cf18012120144e4c3c7ac4c949c204234651fff72eee'
```

After all checks pass, paste this interactive write **alone** and confirm
the script's exact prompt.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934 /sdcard/Download/LapisLab/images/k450-isolated-a.img 1ac8a90fc6e27231e048cf18012120144e4c3c7ac4c949c204234651fff72eee'
```

Before manual reboot, independently verify the complete partition.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 1ac8a90fc6e27231e048cf18012120144e4c3c7ac4c949c204234651fff72eee | /system/bin/sha256sum -c -'
```

## Observation

This image requests COLD automatically before launchd. No Termux cache
manipulation. Select iOS manually with Volume Up. Write down times of
Apple logo, first visible Lock Screen and brightness/flicker. Cache
compilation may make the first boot longer. Leave touch idle for the
isolated A/B tests (start 80s after rc.jobs starts). Expected six
independent groups case2/16/2/16/16/2, then same-group fresh and reused
pairs; ten result records, eight child outcomes. The original cases
and all four-lane pixel maps remain unchanged; conditional C/D and
independent observer belong to a subsequent separate round if needed.
At about 200–230s after the Lock Screen or after diagnostic completion,
try unlock and note actual visible response, then return Android. If
boot is much slower, allow more time and report the elapsed duration.
For a future warm/restore comparison allow a normal successful var_store
save (watcher interval 300s after launchd); confirm from returned log,
since pre-launchd rename only changes the restored RAM volume and the
old persistent store remains recoverable until save. Do not assume
warm artifacts persisted if that save was absent. Collect promptly to
reduce ring overwrite.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K450-ISOLATED'
```

Send SWEETLOG and observed behavior. Check retained slots 18–24:
COLD_READY with files=0/0, graphics/first persistent lookup after init
end, actual native/NIR misses and compiles, no NOT_VERIFIED_COLD or
pipeline mirror fallback. Hardware verification is pending.
Leave K450 Isolated installed if successful for the next verified
direct transition. To explicitly restore stock when needed:

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 1ac8a90fc6e27231e048cf18012120144e4c3c7ac4c949c204234651fff72eee'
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

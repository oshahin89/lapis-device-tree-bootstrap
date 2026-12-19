# K452-L mobile procedure (COLD requested)

Original payload and gzip/four ZIP parts were independently verified.
Current expected boot_a is K452-G
`b4af966cca2c6757a616db071db16935c772d6eb79f991c1115561d0b44623b3`.
Use the previously tested [verified direct transition](../mobile-lab/TEST_TO_TEST.md)
scripts. Keep external fastboot host, working cable, unlocked bootloader,
exact stock image and full backup verified before testing. Termux cannot
recover an Android boot failure. Do not touch boot_b.

## Download / reconstruct

Download the full archive or all four private ZIPs into /sdcard/Download.
Full archive: 26989165 bytes, SHA-256
`cb6f414e91259d364cdf99786e5bd060a1a6c1c967eef4e75221bc54985f309d`.
If downloading parts, run this block (requires Termux unzip and gzip).

```bash
cd /sdcard/Download || exit 1
sha256sum -c <<'SUMS' &&
34ab5585d5b1cf6d9e8f450630620ac45d23deb7e643222d3a3e7b235414caee  k452-l-part-01.zip
f9a4d772e85742ad212ab05475da1e94051f6da16b4d3a3384a5e957129de31e  k452-l-part-02.zip
808f9eb0971225c97478d9590ffb3ab04862753add5fecf310ba11446677c575  k452-l-part-03.zip
20f381fc0e6bb01b6810c33df4ee54511f88f69c84f6a640ccf1dda262110030  k452-l-part-04.zip
SUMS
for part in 01 02 03 04; do
    unzip -p "k452-l-part-$part.zip" "k452-l-a.img.gz.part-$part" || exit 1
done > k452-l-a.img.gz
```

Verify archive and exact decompressed image, regardless of download route.

```bash
cd /sdcard/Download || exit 1
mkdir -p /sdcard/Download/LapisLab/images
test "$(stat -c %s k452-l-a.img.gz)" = 26989165 &&
printf '%s  %s\n' cb6f414e91259d364cdf99786e5bd060a1a6c1c967eef4e75221bc54985f309d k452-l-a.img.gz | sha256sum -c - &&
gzip -t k452-l-a.img.gz &&
gzip -dc k452-l-a.img.gz > /sdcard/Download/LapisLab/images/k452-l-a.img &&
test "$(stat -c %s /sdcard/Download/LapisLab/images/k452-l-a.img)" = 67108864 &&
printf '%s  %s\n' 48554f7ccc15f937647817b9d53442f4705a0d7adefebef8fba6fdeaf3c762f0 /sdcard/Download/LapisLab/images/k452-l-a.img | sha256sum -c -
```

## Device check and dry run

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" b4af966cca2c6757a616db071db16935c772d6eb79f991c1115561d0b44623b3 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 b4af966cca2c6757a616db071db16935c772d6eb79f991c1115561d0b44623b3 /sdcard/Download/LapisLab/images/k452-l-a.img 48554f7ccc15f937647817b9d53442f4705a0d7adefebef8fba6fdeaf3c762f0'
```

After all checks pass, paste this interactive write **alone** and confirm
the script's exact prompt.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 b4af966cca2c6757a616db071db16935c772d6eb79f991c1115561d0b44623b3 /sdcard/Download/LapisLab/images/k452-l-a.img 48554f7ccc15f937647817b9d53442f4705a0d7adefebef8fba6fdeaf3c762f0'
```

Before manual reboot, independently verify the complete partition.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 48554f7ccc15f937647817b9d53442f4705a0d7adefebef8fba6fdeaf3c762f0 | /system/bin/sha256sum -c -'
```

## Observation

Only after independent readback passes, reboot manually and choose iOS with Volume Up at the existing prompt. COLD requested under the original fail-closed storage guard. Original timeline with intrusive sample queries and readbacks. Check armed, candidate, rejection and end records.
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
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K452-L'
```

Send the original SWEETLOG privately with its SHA-256 and timings. Require successful initialization, empty active directories, ordered graphics startup, initial misses and fresh compilations for any COLD claim. WARM is a separate control. No routine stock restore between verified tests. For explicit recovery from this exact image only, paste the following interactive command alone.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 48554f7ccc15f937647817b9d53442f4705a0d7adefebef8fba6fdeaf3c762f0'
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

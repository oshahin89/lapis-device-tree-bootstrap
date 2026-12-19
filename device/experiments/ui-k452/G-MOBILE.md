# K452-G mobile procedure (COLD requested)

Original payload and gzip/four ZIP parts were independently verified.
Current expected boot_a is K452-O
`aca30222fd4a2390a81bdd9f2f268a2eb5844f530b960068a9bf79065983d890`.
Use the previously tested [verified direct transition](../mobile-lab/TEST_TO_TEST.md)
scripts. Keep external fastboot host, working cable, unlocked bootloader,
exact stock image and full backup verified before testing. Termux cannot
recover an Android boot failure. Do not touch boot_b.

## Download / reconstruct

Download the full archive or all four private ZIPs into /sdcard/Download.
Full archive: 26974764 bytes, SHA-256
`aa6fc1833c3edd0a6830a6a1afa733a5d21db8fd6d74da7e20396f7656c0bf04`.
If downloading parts, run this block (requires Termux unzip and gzip).

```bash
cd /sdcard/Download || exit 1
sha256sum -c <<'SUMS' &&
3f03de73a9d2787e2d4b5d5073c56b84df149bc0230a91448d4fc612d752de19  k452-g-part-01.zip
910468e9c8a762b860c49612d877ffadd985702aeb6ac9559129790a45248928  k452-g-part-02.zip
e74b530f65451db311afcad1bb31471d52d9fb98af187121002e55e2baa83016  k452-g-part-03.zip
391208b0d768d7836a044d8d7ca1ce660f218559043905bf6650ed56590d97e7  k452-g-part-04.zip
SUMS
for part in 01 02 03 04; do
    unzip -p "k452-g-part-$part.zip" "k452-g-a.img.gz.part-$part" || exit 1
done > k452-g-a.img.gz
```

Verify archive and exact decompressed image, regardless of download route.

```bash
cd /sdcard/Download || exit 1
mkdir -p /sdcard/Download/LapisLab/images
test "$(stat -c %s k452-g-a.img.gz)" = 26974764 &&
printf '%s  %s\n' aa6fc1833c3edd0a6830a6a1afa733a5d21db8fd6d74da7e20396f7656c0bf04 k452-g-a.img.gz | sha256sum -c - &&
gzip -t k452-g-a.img.gz &&
gzip -dc k452-g-a.img.gz > /sdcard/Download/LapisLab/images/k452-g-a.img &&
test "$(stat -c %s /sdcard/Download/LapisLab/images/k452-g-a.img)" = 67108864 &&
printf '%s  %s\n' b4af966cca2c6757a616db071db16935c772d6eb79f991c1115561d0b44623b3 /sdcard/Download/LapisLab/images/k452-g-a.img | sha256sum -c -
```

## Device check and dry run

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" aca30222fd4a2390a81bdd9f2f268a2eb5844f530b960068a9bf79065983d890 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 aca30222fd4a2390a81bdd9f2f268a2eb5844f530b960068a9bf79065983d890 /sdcard/Download/LapisLab/images/k452-g-a.img b4af966cca2c6757a616db071db16935c772d6eb79f991c1115561d0b44623b3'
```

After all checks pass, paste this interactive write **alone** and confirm
the script's exact prompt.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 aca30222fd4a2390a81bdd9f2f268a2eb5844f530b960068a9bf79065983d890 /sdcard/Download/LapisLab/images/k452-g-a.img b4af966cca2c6757a616db071db16935c772d6eb79f991c1115561d0b44623b3'
```

Before manual reboot, independently verify the complete partition.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" b4af966cca2c6757a616db071db16935c772d6eb79f991c1115561d0b44623b3 | /system/bin/sha256sum -c -'
```

## Observation

Only after independent readback passes, reboot manually and choose iOS with Volume Up at the existing prompt. COLD requested under the original fail-closed storage guard. Passive live compositor with shifted timeline. Compare against K451-C.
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
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K452-G'
```

Send the original SWEETLOG privately with its SHA-256 and timings. Require successful initialization, empty active directories, ordered graphics startup, initial misses and fresh compilations for any COLD claim. WARM is a separate control. No routine stock restore between verified tests. For explicit recovery from this exact image only, paste the following interactive command alone.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh b4af966cca2c6757a616db071db16935c772d6eb79f991c1115561d0b44623b3'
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

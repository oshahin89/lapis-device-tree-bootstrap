# Test primary first, then separate early-readback

Restore and independently verify stock boot_a between the two images.

# K448-NONFINITE Termux hardware test

Keep the handset in Android during preparation. Before flashing, have
a separate working fastboot host, a data cable, an unlocked bootloader,
and a verified stock boot image already on that host. Independently
verify the handset enters fastboot and reports product `lapis`,
current slot `a` and `boot_a` size `0x4000000`. The off-device stock
image must be 67,108,864 bytes with SHA-256
`93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`.
If Android fails to boot, enter the bootloader physically and use the
separate host with `fastboot flash boot_a /absolute/path/to/verified-stock.img`
after verifying those values. Termux depends on Android booting.

## Prepare from one gzip or four ZIPs

Save the full gzip or all four numbered parts into Android Downloads.
The fallback uses Termux `unzip`. This block verifies the archive or
every ZIP, then checks the reconstructed archive and final image.

```bash
bash <<'K448-NONFINITE_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k448-nonfinite-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k448-nonfinite.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K448-NONFINITE_PARTS'
117ae5e121507c97581d2d800de2f9ba40e374855d2677bb5b7d3c9a9dd611d9  k448-nonfinite-part-01.zip
b2eaf88da043bb527f7822cffadfd0063938bf68cccf331c298d37b344e90d36  k448-nonfinite-part-02.zip
72d122b158de5136e706bada4ce4a6e3cec6433cf7a00d1492a31341c6336b5f  k448-nonfinite-part-03.zip
76715873e025a27ecf46948c3dc1c03cdbc2ca1b807b2e02f014be2965110dc0  k448-nonfinite-part-04.zip
K448-NONFINITE_PARTS
    for part in 01 02 03 04; do
        unzip -p "k448-nonfinite-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26954107
printf '%s  %s\n' 57c0a3da2afe5b765fb793ab997880c797014a5822842471b1960d64d458b5d0 "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=8e7c3b5cc5de655e5a7f1359fcc514578112e3f3312c6a8d8c114c021e35363b
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K448-NONFINITE_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k448-nonfinite-a.img 8e7c3b5cc5de655e5a7f1359fcc514578112e3f3312c6a8d8c114c021e35363b'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k448-nonfinite-a.img 8e7c3b5cc5de655e5a7f1359fcc514578112e3f3312c6a8d8c114c021e35363b'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 8e7c3b5cc5de655e5a7f1359fcc514578112e3f3312c6a8d8c114c021e35363b | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and use Volume Up to select iOS. Note whether the display is black immediately or changes, along with any flicker. Nineteen offscreen tests start about 80 seconds after the boot job begins. Try unlock and left/right gestures at 125–155 seconds. Return to Android around 185–195 seconds to preserve the early trace and new result maps. Multiple child timeouts may leave a partial done mask; send the log in any case. Collect before restoring stock.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K448-NONFINITE'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 8e7c3b5cc5de655e5a7f1359fcc514578112e3f3312c6a8d8c114c021e35363b'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.

---

# K448-EARLY-READBACK Termux hardware test

Keep the handset in Android during preparation. Before flashing, have
a separate working fastboot host, a data cable, an unlocked bootloader,
and a verified stock boot image already on that host. Independently
verify the handset enters fastboot and reports product `lapis`,
current slot `a` and `boot_a` size `0x4000000`. The off-device stock
image must be 67,108,864 bytes with SHA-256
`93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`.
If Android fails to boot, enter the bootloader physically and use the
separate host with `fastboot flash boot_a /absolute/path/to/verified-stock.img`
after verifying those values. Termux depends on Android booting.

## Prepare from one gzip or four ZIPs

Save the full gzip or all four numbered parts into Android Downloads.
The fallback uses Termux `unzip`. This block verifies the archive or
every ZIP, then checks the reconstructed archive and final image.

```bash
bash <<'K448-EARLY-READBACK_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k448-early-readback-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k448-early-readback.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K448-EARLY-READBACK_PARTS'
7db04e4bf7b022f6e6c0bc140239be98ee26a0f9b33f374f37486be493da4cdb  k448-early-readback-part-01.zip
72674628779707358b7b684069174e71a5cd195eddcb68c8dda4e86db3e2d6bd  k448-early-readback-part-02.zip
f8478d329007cbed0289007046736b08091afe4d242b8ee9557bb94e7d902116  k448-early-readback-part-03.zip
20fcc8f1b35190b775be4c06d0ad7e66351ff2ebbde26c4984742897f5c0f166  k448-early-readback-part-04.zip
K448-EARLY-READBACK_PARTS
    for part in 01 02 03 04; do
        unzip -p "k448-early-readback-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26954464
printf '%s  %s\n' ef1630afe97b249b3e71c004a1a6270a37c2dc9379de9008aea3ebf11bb8926c "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=b2447f64334c0802f2e3e4387b36b4364addf25ad79137e294854f231e6ce3cd
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K448-EARLY-READBACK_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k448-early-readback-a.img b2447f64334c0802f2e3e4387b36b4364addf25ad79137e294854f231e6ce3cd'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k448-early-readback-a.img b2447f64334c0802f2e3e4387b36b4364addf25ad79137e294854f231e6ce3cd'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" b2447f64334c0802f2e3e4387b36b4364addf25ad79137e294854f231e6ce3cd | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

After independently verified stock restoration from the primary experiment, reboot manually and select iOS with Volume Up. This image performs only the bounded early active readbacks; no automatic offscreen tests. Observe brightness and physical output from the beginning, try a swipe if useful, and return to Android around 100–110 seconds to keep startup provenance. Record if the active image differs from passive. Collect before restoring stock.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K448-EARLY-READBACK'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh b2447f64334c0802f2e3e4387b36b4364addf25ad79137e294854f231e6ce3cd'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.

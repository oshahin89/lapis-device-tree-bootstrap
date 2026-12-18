# K429-BASELINE Termux hardware test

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
bash <<'K429-BASELINE_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k429-r32floata.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k429-baseline.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K429-BASELINE_PARTS'
ee5fb4e503fe5dd130325e674949aa808a47e0d33beb007808a0638cc8f21b4e  k429-baseline-part-01.zip
8bebdbc178ef2b9d8566cf85228deaee34b486d51a25d08da8202a54be53562c  k429-baseline-part-02.zip
f7154a4ed357fd9a75ed947bb73464acad09793ebf368a11814e21f034747fb7  k429-baseline-part-03.zip
36fad528754f83594fb1dc642aa8e68b66b03dab165ad6dcc470079439200927  k429-baseline-part-04.zip
K429-BASELINE_PARTS
    for part in 01 02 03 04; do
        unzip -p "k429-baseline-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26934985
printf '%s  %s\n' dc6e376654833d4465c46854737028f4bcaa3434c60e30f99e8bcb7b63ec1eb9 "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=a99a16a8a2f7f2e0e018766adeb19235311592c2adea9d714ae73b66b080ec0e
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K429-BASELINE_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k429-r32floata.img a99a16a8a2f7f2e0e018766adeb19235311592c2adea9d714ae73b66b080ec0e'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k429-r32floata.img a99a16a8a2f7f2e0e018766adeb19235311592c2adea9d714ae73b66b080ec0e'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" a99a16a8a2f7f2e0e018766adeb19235311592c2adea9d714ae73b66b080ec0e | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and select iOS with Volume Up, unplug USB/charger during the iOS interval. Record elapsed times and what is actually visible at startup, Lock Screen and unlock. From 125–155 seconds try a left/right Home swipe, Settings and return Home, then Control Center if visible. Use the same interaction timing on K448 primary. Keep Safari closed. Return to Android around 185–195 seconds; if the image freezes earlier, record the last visible screen and perform one additional swipe before returning. Collect before restoring stock. This exact original K429 image has older capped observers; a separate longer run is useful if the first comparison reproduces visible progression. Preserve the shader caches and note observed warm-up or cache-hit counts.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K429-BASELINE'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh a99a16a8a2f7f2e0e018766adeb19235311592c2adea9d714ae73b66b080ec0e'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.

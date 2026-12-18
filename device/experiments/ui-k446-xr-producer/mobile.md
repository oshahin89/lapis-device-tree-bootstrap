# K446-XR-PRODUCER Termux hardware test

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
bash <<'K446-XR-PRODUCER_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k446-xr-producer-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k446-xr-producer.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K446-XR-PRODUCER_PARTS'
bd7ba23c7307db6ab532d283581ad4ba5311206b72c265c1104a19210789e7e2  k446-xr-producer-part-01.zip
c9583925c4bd37b63f282749f0a6ad540d163664749ddf54d7bd798b0c93ade5  k446-xr-producer-part-02.zip
560ce4e82cd6c14292b6287fdb2a03e07500d0ea224a6326c321807e85c1ae66  k446-xr-producer-part-03.zip
87863a20a8dd13688cf39d9e55264cd0b9c993019731d78a25bd4d74ce70717e  k446-xr-producer-part-04.zip
K446-XR-PRODUCER_PARTS
    for part in 01 02 03 04; do
        unzip -p "k446-xr-producer-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26967750
printf '%s  %s\n' 5459876bbc7ef8d5e1b53007076f35bf118478c3cb62207e7174652b519e1342 "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=cecb371fd7fec6af0532b256590fa1fd899ff7803c8dca431645f78cc4637455
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K446-XR-PRODUCER_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k446-xr-producer-a.img cecb371fd7fec6af0532b256590fa1fd899ff7803c8dca431645f78cc4637455'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k446-xr-producer-a.img cecb371fd7fec6af0532b256590fa1fd899ff7803c8dca431645f78cc4637455'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" cecb371fd7fec6af0532b256590fa1fd899ff7803c8dca431645f78cc4637455 | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and use Volume Up to select iOS. Note the initial visible brightness, flicker, Lock Screen and whether it changes after a swipe. Nine offscreen controls start after 60 seconds; live tracing remains passive. Begin swiping around 120 seconds after selecting iOS and repeat unlock and left/right swipes between 125 and 155 seconds. Note physical response and timing, then return Android around 160–170 seconds to keep the late trace and private shader witnesses in the ring. If the display is black, note whether it was black from boot or became black later. Return to Android and run collection before stock restoration.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K446-XR-PRODUCER'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh cecb371fd7fec6af0532b256590fa1fd899ff7803c8dca431645f78cc4637455'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.

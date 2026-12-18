# Test spatial first, then optional readback

Restore stock and independently verify full boot_a between images.
Both variants require the same independent fastboot recovery prerequisites.

# K444-SPATIAL Termux hardware test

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
bash <<'K444-SPATIAL_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k444-spatial-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k444-spatial.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K444-SPATIAL_PARTS'
2e41d63685192599a2141cbe82410f3543631dbe4be4e7b9675e23af4955ee9b  k444-part-01.zip
6afd03d0132252038d79ef647fd13ed31ec40e67bcdfe0b8703af8d2994293ba  k444-part-02.zip
a77d41b6f52ed62ab38a889c7bd791279caafcb8f8b61a66f2d78a018a1c7706  k444-part-03.zip
9bbe8edc70ebf24e20cea970bd48a47026b8bb2c0d9d75414847d96747c5e807  k444-part-04.zip
K444-SPATIAL_PARTS
    for part in 01 02 03 04; do
        unzip -p "k444-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26942623
printf '%s  %s\n' 99ca06a1cb1ba741930dcc08fe3ce3adcb87296953c2f6781d180267d89b3289 "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=13e5b8aec38421be859cda12a98b4938fd83a28646e81666378b68eeef020a11
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K444-SPATIAL_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k444-spatial-a.img 13e5b8aec38421be859cda12a98b4938fd83a28646e81666378b68eeef020a11'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k444-spatial-a.img 13e5b8aec38421be859cda12a98b4938fd83a28646e81666378b68eeef020a11'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 13e5b8aec38421be859cda12a98b4938fd83a28646e81666378b68eeef020a11 | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and use Volume Up to select iOS. Note what appears on
Lock Screen and whether it changes after a swipe. Begin swiping around 120 seconds after selecting iOS and repeat unlock and left/right swipes between 125 and 155 seconds. Note physical response and timing, then return Android around 160–170 seconds to keep the late trace in the ring. Return to Android and run collection before stock restoration.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K444-SPATIAL'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 13e5b8aec38421be859cda12a98b4938fd83a28646e81666378b68eeef020a11'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.


---

# K444-READBACK Termux hardware test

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
bash <<'K444-READBACK_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k444-readback-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k444-readback.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K444-READBACK_PARTS'
078875008d406a22b0c962a8da9ed78dac7479c8007e0980c0a8086105cfaabb  k444-readback-part-01.zip
bd862957504584b6af0816dff1aed8714f66239f60d01203b9872772c41b7594  k444-readback-part-02.zip
81bc0e66ec7f583f6565e1d255ab9c33d6bce058f5be164a758231b8d108bdbb  k444-readback-part-03.zip
b53a901ad68e827681bbaad1c347ec34993a187edc29014228f117144471ec4f  k444-readback-part-04.zip
K444-READBACK_PARTS
    for part in 01 02 03 04; do
        unzip -p "k444-readback-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26943727
printf '%s  %s\n' cdcc235c79d9d8e027706da1324e742e0db6b146b2f52597a9b68a2fb8edd439 "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=3d7f53c12c66981dc171d71d6e3c49c4b3944523ad511fcb63a153c2d77926fd
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K444-READBACK_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k444-readback-a.img 3d7f53c12c66981dc171d71d6e3c49c4b3944523ad511fcb63a153c2d77926fd'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k444-readback-a.img 3d7f53c12c66981dc171d71d6e3c49c4b3944523ad511fcb63a153c2d77926fd'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 3d7f53c12c66981dc171d71d6e3c49c4b3944523ad511fcb63a153c2d77926fd | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and use Volume Up to select iOS. Note what appears on
Lock Screen and whether it changes after a swipe. Begin swiping around 120 seconds after selecting iOS and repeat unlock and left/right swipes between 125 and 155 seconds. Note physical response and timing, then return Android around 160–170 seconds to keep the late trace in the ring. Return to Android and run collection before stock restoration.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K444-READBACK'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 3d7f53c12c66981dc171d71d6e3c49c4b3944523ad511fcb63a153c2d77926fd'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.

# Test passive producer first, then active readback

Restore stock and independently verify full boot_a between images.
Both variants require the same independent fastboot recovery prerequisites.

# K445-PRODUCER Termux hardware test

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
bash <<'K445-PRODUCER_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k445-producer-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k445-producer.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K445-PRODUCER_PARTS'
e80ba80197cabb6d857520248e6e3b537bed444477a6277275e3f180338fc0c7  k445-producer-part-01.zip
3258ad4da76daf6fcbc8ca5cbfd73df9fc01e98bd2b0bcb18feb258f7e6efff6  k445-producer-part-02.zip
ac8d0d0dc802685a6c4f14dfc480b96fa9c6987611323f2f2fce874dc5c05d58  k445-producer-part-03.zip
bf1adcb0a3d965510118b32462067f8566704e1d9e39d0c89b73c5441e3af200  k445-producer-part-04.zip
K445-PRODUCER_PARTS
    for part in 01 02 03 04; do
        unzip -p "k445-producer-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26964196
printf '%s  %s\n' 0ce2dd8af15b59ec946edc88da72bf7063fffa8b69964f411293c2aa5d56d97e "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=6f0c9ee56781ccdbfceecaa92bd1f386c7d517f76a842c219890bfe3c7b4794d
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K445-PRODUCER_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k445-producer-a.img 6f0c9ee56781ccdbfceecaa92bd1f386c7d517f76a842c219890bfe3c7b4794d'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k445-producer-a.img 6f0c9ee56781ccdbfceecaa92bd1f386c7d517f76a842c219890bfe3c7b4794d'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 6f0c9ee56781ccdbfceecaa92bd1f386c7d517f76a842c219890bfe3c7b4794d | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and use Volume Up to select iOS. Note what appears on
Lock Screen and whether it changes after a swipe. Begin swiping around 120 seconds after selecting iOS and repeat unlock and left/right swipes between 125 and 155 seconds. Note physical response and timing, then return Android around 160–170 seconds to keep the late trace in the ring. Return to Android and run collection before stock restoration.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K445-PRODUCER'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 6f0c9ee56781ccdbfceecaa92bd1f386c7d517f76a842c219890bfe3c7b4794d'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.


---

# K445-READBACK Termux hardware test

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
bash <<'K445-READBACK_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k445-readback-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k445-readback.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K445-READBACK_PARTS'
1391a565db5ed7172af4c827fef7bc00fd9d82a3463c7f0084e5a2c7cb99a128  k445-readback-part-01.zip
4c98f50b2b0fe4b08719c940c900794779b2fc1e982599d1ac81c40cdffa1098  k445-readback-part-02.zip
9c15be6ca6bd52dffefc8f3bb3e2d03396e97ce36dc4d5324dc71bd4120789da  k445-readback-part-03.zip
7c6a3de12c54264fd4a8ccacbb65998af7e90f4f0de0c8f1435c501267d1f2b3  k445-readback-part-04.zip
K445-READBACK_PARTS
    for part in 01 02 03 04; do
        unzip -p "k445-readback-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26966536
printf '%s  %s\n' 80d3cc8eee31d92c42e7cd831a42fd6b9ac19e289e8b822b32d0e4362af20f5b "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=4eb10246adf1ae4fd1bd94b9cd9eb76b62f1e149fe3e521d91da76986aeb8164
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K445-READBACK_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k445-readback-a.img 4eb10246adf1ae4fd1bd94b9cd9eb76b62f1e149fe3e521d91da76986aeb8164'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k445-readback-a.img 4eb10246adf1ae4fd1bd94b9cd9eb76b62f1e149fe3e521d91da76986aeb8164'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 4eb10246adf1ae4fd1bd94b9cd9eb76b62f1e149fe3e521d91da76986aeb8164 | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and use Volume Up to select iOS. Note what appears on
Lock Screen and whether it changes after a swipe. Begin swiping around 120 seconds after selecting iOS and repeat unlock and left/right swipes between 125 and 155 seconds. Note physical response and timing, then return Android around 160–170 seconds to keep the late trace in the ring. Return to Android and run collection before stock restoration.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K445-READBACK'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 4eb10246adf1ae4fd1bd94b9cd9eb76b62f1e149fe3e521d91da76986aeb8164'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.

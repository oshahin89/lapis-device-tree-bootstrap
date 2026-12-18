# K443 Termux hardware test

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
bash <<'K443_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k443-native-views-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k443.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K443_PARTS'
479c5be7b2dd44ed25b1c61a1ccba14877ecb7c0eabcf02d6868d9373f71f5bf  k443-part-01.zip
81a0192b1cd29d7761a62da6e61c257583c38a331148ab54a75f6bd5ea2efefd  k443-part-02.zip
be4c1b8474f0bc61cfef863267c7f298a6fcc401f8c452d69a3476c32d280d35  k443-part-03.zip
43127576ee111059b032eacb6f3f96361912364bf5f98766a63cd851d5c590bc  k443-part-04.zip
K443_PARTS
    for part in 01 02 03 04; do
        unzip -p "k443-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26939218
printf '%s  %s\n' 14257cb453a2318695aa208ba41786dbeaa84af77c2b74dcfc2eb60c4b0dad8d "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=bb54646c5380805ccfca79ba808b61cf5bfa71dff3a422fdcb2bb1ceb6991855
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K443_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k443-native-views-a.img bb54646c5380805ccfca79ba808b61cf5bfa71dff3a422fdcb2bb1ceb6991855'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k443-native-views-a.img bb54646c5380805ccfca79ba808b61cf5bfa71dff3a422fdcb2bb1ceb6991855'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" bb54646c5380805ccfca79ba808b61cf5bfa71dff3a422fdcb2bb1ceb6991855 | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and use Volume Up to select iOS. Note what appears on
Lock Screen and whether it changes after a swipe. Begin swiping around 120 seconds after selecting iOS and repeat unlock and left/right swipes between 125 and 155 seconds. Note physical response and timing, then collect the log. Return to Android and run collection before stock restoration.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K443'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh bb54646c5380805ccfca79ba808b61cf5bfa71dff3a422fdcb2bb1ceb6991855'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.

# K442 Termux hardware test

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
bash <<'K442_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k442-live-views-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k442.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K442_PARTS'
9318ed54c8faf5cc01f6ad4ef497dcbd40b8484a29e2db3cd8bbbca4fdbc018e  k442-part-01.zip
9a92a992bc3e115289b29a1884b01d35b27782ee6c6ac06b637791da9b916ccf  k442-part-02.zip
22728ac18a67072c0d971d2bce824d55032add50df9c41829f78c63407966b4f  k442-part-03.zip
4d78fcf01793c7b1aba75ef613d727ab3dbe3bbc21d4a65fe97a740a457c5941  k442-part-04.zip
K442_PARTS
    for part in 01 02 03 04; do
        unzip -p "k442-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26933215
printf '%s  %s\n' 60f0430d089360c40741b344aac35a24ac401af705f5a299eb20e38164cd6fbc "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=c6a9c0593a5b19c1d5855b2bb015cbbd5c531ce35128889f57d5840fdaa2fe22
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K442_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k442-live-views-a.img c6a9c0593a5b19c1d5855b2bb015cbbd5c531ce35128889f57d5840fdaa2fe22'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k442-live-views-a.img c6a9c0593a5b19c1d5855b2bb015cbbd5c531ce35128889f57d5840fdaa2fe22'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" c6a9c0593a5b19c1d5855b2bb015cbbd5c531ce35128889f57d5840fdaa2fe22 | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and use Volume Up to select iOS. Note what appears on
Lock Screen and whether it changes after a swipe. Between about 105 and 145 seconds after iOS boot, try a swipe in each direction and note the time and physical response. Return to Android and run collection before stock restoration.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K442'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh c6a9c0593a5b19c1d5855b2bb015cbbd5c531ce35128889f57d5840fdaa2fe22'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.

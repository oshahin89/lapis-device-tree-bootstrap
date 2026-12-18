# K447-RUNTIME-REPLAY Termux hardware test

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
bash <<'K447-RUNTIME-REPLAY_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k447-runtime-replay-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k447-runtime-replay.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K447-RUNTIME-REPLAY_PARTS'
6c41c8745b4853d0aa4d42bba3997916718f1f8cf09f5efd5faba28c6329cb5b  k447-runtime-replay-part-01.zip
db7f45c435299698242455b11d2e2f9c36a68b6cb2694985af9550a20b1af480  k447-runtime-replay-part-02.zip
98e2babeb490273d16c34adcc108efb923cc4a494854c28e1b87ea28b415f60c  k447-runtime-replay-part-03.zip
644ff182a59f69f6d8a7619fa0b8c446810f2f1e15bc2922f34b16384ea45528  k447-runtime-replay-part-04.zip
K447-RUNTIME-REPLAY_PARTS
    for part in 01 02 03 04; do
        unzip -p "k447-runtime-replay-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26948737
printf '%s  %s\n' ae0735208a213560b537421a30d3b961f6a5883e66d1ac116fd2bf18a6ab73b4 "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=a3799f5b00c284db73339a43b32e78a0f8fb35379e0822ceda861cf58f93da73
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K447-RUNTIME-REPLAY_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k447-runtime-replay-a.img a3799f5b00c284db73339a43b32e78a0f8fb35379e0822ceda861cf58f93da73'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k447-runtime-replay-a.img a3799f5b00c284db73339a43b32e78a0f8fb35379e0822ceda861cf58f93da73'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" a3799f5b00c284db73339a43b32e78a0f8fb35379e0822ceda861cf58f93da73 | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and use Volume Up to select iOS. Note the initial visible brightness, flicker, Lock Screen and whether it changes after a swipe. Twelve isolated offscreen exact-runtime replay cases start after 60 seconds; live tracing remains passive. Begin swiping around 120 seconds after selecting iOS and repeat unlock and left/right swipes between 125 and 155 seconds. Note physical response and timing, then return Android around 170–180 seconds to keep the late trace and private shader witnesses in the ring. If the display is black, note whether it was black from boot or became black later. Return to Android and run collection before stock restoration.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K447-RUNTIME-REPLAY'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh a3799f5b00c284db73339a43b32e78a0f8fb35379e0822ceda861cf58f93da73'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.

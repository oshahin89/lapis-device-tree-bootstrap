# Test late first, then active, then allocator

The owner has completed the Late test and requested direct verified
test-to-test transitions. Use the [updated mobile kit and exact
Late → Active → Allocator commands](../mobile-lab/TEST_TO_TEST.md).
The archive preparation blocks below remain valid. Their stock-only
flash commands are the original alternative if stock has been restored.

Restore and verify stock between each independent image.

# K449-LATE Termux hardware test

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
bash <<'K449-LATE_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k449-late-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k449-late.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K449-LATE_PARTS'
8ca1d1b9dd598bb7d0a4b2d7228abef1ccb2c310e69ddc0886ae5ad5dc64269a  k449-late-part-01.zip
585a972eb142297584a2e8b942b89abb4639794e3dd5be28ae894d45319231fa  k449-late-part-02.zip
98422acd143716a520d4bb4ced362a0fd15886cff5d9ce694935fb89850f3b50  k449-late-part-03.zip
e9d9e976d7f441ae5183e36f023e2c6b106656bac06c4f0b45655c8dfb5f53a8  k449-late-part-04.zip
K449-LATE_PARTS
    for part in 01 02 03 04; do
        unzip -p "k449-late-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26955425
printf '%s  %s\n' 6f42618a7c6b74a45b1702b0963b88a3358a7a491e905f70c907d4e04de88b9f "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=4fdf20597ae022af626cebc6a46bc0e02958a98dd13ff64a988005437ddc4034
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K449-LATE_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k449-late-a.img 4fdf20597ae022af626cebc6a46bc0e02958a98dd13ff64a988005437ddc4034'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k449-late-a.img 4fdf20597ae022af626cebc6a46bc0e02958a98dd13ff64a988005437ddc4034'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 4fdf20597ae022af626cebc6a46bc0e02958a98dd13ff64a988005437ddc4034 | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and select iOS with Volume Up. Disconnect USB/charger during the observation period. Count time from selecting iOS, noting actual Lock Screen timing (boot log time may differ by several seconds). 75–105s observe Lock Screen and brightness, 105–135s try unlock, 135–165s swipe Home pages, 165–195s try Settings and return Home if possible, 195–220s try Control Center. Record visible image/brightness at each phase and whether the known gestures were possible. Return Android by 230s, collect immediately before restoring stock. Even if screen is stale, do not perform unknown blind actions. The active variant introduces GPU transfers; record if visual behavior differs. Stop earlier if needed.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K449-LATE'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 4fdf20597ae022af626cebc6a46bc0e02958a98dd13ff64a988005437ddc4034'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.

---

# K449-ACTIVE Termux hardware test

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
bash <<'K449-ACTIVE_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k449-active-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k449-active.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K449-ACTIVE_PARTS'
f0361b7b4f370f59d78c49632a1b45111ca2a5a74a998b97357debff0deda818  k449-active-part-01.zip
5c84fff3a04fa48eb84400470bf5ceb23c80dc2e8997ee11f9168440a0c1a8af  k449-active-part-02.zip
06ca838fa1bc03e577d9c3c8ed0e3cf8bc2d8767499617d52faa9460b1e7958c  k449-active-part-03.zip
b16277506dd565bafbff67edebf62360f0267cf0371f28595de3537877a7d675  k449-active-part-04.zip
K449-ACTIVE_PARTS
    for part in 01 02 03 04; do
        unzip -p "k449-active-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26957115
printf '%s  %s\n' 2d6f6f8c669b8def09799f9b06deb72308f40bf29ac7476fe357316d1766f0fd "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K449-ACTIVE_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k449-active-a.img 3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k449-active-a.img 3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064 | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and select iOS with Volume Up. Disconnect USB/charger during the observation period. Count time from selecting iOS, noting actual Lock Screen timing (boot log time may differ by several seconds). 75–105s observe Lock Screen and brightness, 105–135s try unlock, 135–165s swipe Home pages, 165–195s try Settings and return Home if possible, 195–220s try Control Center. Record visible image/brightness at each phase and whether the known gestures were possible. Return Android by 230s, collect immediately before restoring stock. Even if screen is stale, do not perform unknown blind actions. The active variant introduces GPU transfers; record if visual behavior differs. Stop earlier if needed.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K449-ACTIVE'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.

---

# K449-ALLOCATOR Termux hardware test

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
bash <<'K449-ALLOCATOR_PREPARE'
set -euo pipefail
cd /sdcard/Download
mkdir -p LapisLab/images
image=k449-allocator-a.img
archive="$image.gz"
work=$(mktemp -d LapisLab/images/.k449-allocator.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
if [ ! -f "$archive" ]; then
    sha256sum -c - <<'K449-ALLOCATOR_PARTS'
3738a0aaf4962ef5147873a92a4b264c9cc2e5f9c7de373d437160c8e83ed96b  k449-allocator-part-01.zip
fcce3c036c1acf3b51c26bcf020d10161e81c47a7fb792a28e56034aea79e3e5  k449-allocator-part-02.zip
5bcf0bc838816745df21457001bf2b96f8b1c1cf40c2e52ab15ad99f31faf83b  k449-allocator-part-03.zip
63108364ec1751b58342c06b05215a23b3e48abf0c2042a5fe36bf1ca2400068  k449-allocator-part-04.zip
K449-ALLOCATOR_PARTS
    for part in 01 02 03 04; do
        unzip -p "k449-allocator-part-$part.zip" "$image.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq 26955351
printf '%s  %s\n' c4b0f8f87c7e4842a23e9c981015cd43682bbb85f72968cbdb1e51083745e00c "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
digest=851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934
printf '%s  %s\n' "$digest" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$image"
test "$(wc -c < "LapisLab/images/$image")" -eq 67108864
printf '%s  %s\n' "$digest" "LapisLab/images/$image" | sha256sum -c -
K449-ALLOCATOR_PREPARE
```

## Read-only preflight and dry run

Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k449-allocator-a.img 851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934'
```

## Interactive flash

Paste this line alone. Confirm with `FLASH-BOOT-A-WITH-RECOVERY` when
the checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k449-allocator-a.img 851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934'
```

Independently verify all of `boot_a`. Require an OK result before the
manual reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934 | /system/bin/sha256sum -c -'
```

## Observe, collect, and restore

Reboot manually and select iOS with Volume Up. Leave the phone unplugged and observe. Isolated cases start after about 80s, run first the prior initialization failures, then reordered pixel comparisons. Return Android at around 185–200s; if tests take longer because of timeouts, collect the available results. Record any visible changes. Collect before stock restoration.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K449-ALLOCATOR'
```

Paste the interactive restore by itself. Confirm with
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934'
```

Verify the full stock partition independently.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh capture and physical observations through the private
conversation.

## Completed hardware state

The owner successfully used the [verified direct transitions](../mobile-lab/TEST_TO_TEST.md) Late→Active→Allocator. All three tests have completed; the current expected boot_a hash is `851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934`. Android is running. The stock-only commands above describe the original individual test procedure. Use the explicit known previous hash and verified receipt for future direct transitions. Routine stock restoration between successful experiments is unnecessary; preserve stock rollback and independent fastboot recovery. No new image is ready.

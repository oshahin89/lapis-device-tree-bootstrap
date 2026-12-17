# K440 testing from Termux

Test **explicit-fetch first**. Restore stock and verify the entire boot_a
before considering the separate **presentation** image. Leave the phone
in Android for preparation. The validated scripts are under
`/data/data/com.termux/files/home/.lapislab-v1/`.

Have an independent host with working fastboot, an unlocked bootloader,
a data cable and the verified stock image already on that host. Verify
that fastboot can see the handset in bootloader mode, product `lapis`,
current slot `a`, and partition size `0x4000000` for `boot_a`. Verify
the host's stock copy is 67,108,864 bytes and its SHA-256 is
`93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`.
For recovery from failed Android boot, use the independent host and
`fastboot flash boot_a /absolute/path/to/verified-stock.img` only after
these checks. Termux and storage on the handset depend on Android
booting.

## Verify and extract either download

Put the full gzip, or all four ZIPs for the same variant, in Android
Downloads. For ZIP fallback Termux also needs `unzip`. Use this full
block as written for the fetch test. To prepare the alternate test,
use the same block with the first line changed to
`bash -s -- presentation <<'K440_PREPARE'`.

```bash
bash -s -- explicit-fetch <<'K440_PREPARE'
set -euo pipefail
cd /sdcard/Download
case "$1" in
    explicit-fetch)
        stem=k440-explicit-fetch-a.img
        prefix=k440
        gzip_size=26927265
        image_sha=7f168c20d553450c95b3679da3e4dd347794068ebe067cd457f70340419538f2
        gzip_sha=9fe1e01ccce301577c27746759df267f0feac7d00ecec8db6644f284721162f4
        parts='9fc9b18c236777c16e638b6a357a4954ba6ce18db5406cb42669d6636007cdcc  k440-part-01.zip
2dd83c775163d3d80826c7fa31d31837ff5ba8ecd21ff959b54b4e6b939fe023  k440-part-02.zip
e1cc9d161c31ffb62adc5bd89c5c2dd97279e807c28fb73951e31d577144e058  k440-part-03.zip
0963f78ca04f34475b6c0dd424e15965a39f0bb3f5858add69e1d03af90f0c83  k440-part-04.zip'
        ;;
    presentation)
        stem=k440-presentation-a.img
        prefix=k440-presentation
        gzip_size=26927919
        image_sha=624d08df01dc09ed9751dd087b776c58001f5982c980ecabdbeae620558b5d33
        gzip_sha=071f7b05a90077704f2492f32edcc6e5f8aa7e9710442f86d6bbbdef9e980201
        parts='59018db8aa4d1ef828dfb568691269ed0ec13e5442c6b1f34f13c7521152a159  k440-presentation-part-01.zip
eef8af14ea9662860920b79d229525a562ebb993437c2c2a639b29b0bd58b451  k440-presentation-part-02.zip
2cbba58f9ea3c8abd839d3bb00cc25630561d3dd02e2b39db1d5eb75a0d3ab6a  k440-presentation-part-03.zip
063f97a59ffba0089bb0c8783399ff768f87bd7e0401ebe62be392eddf6d383a  k440-presentation-part-04.zip'
        ;;
    *) exit 2 ;;
esac
mkdir -p LapisLab/images
work=$(mktemp -d LapisLab/images/.k440.XXXXXX)
trap 'rm -f -- "$work/image.gz" "$work/image"; rmdir -- "$work"' EXIT
archive="$stem.gz"
if [ ! -f "$archive" ]; then
    printf '%s\n' "$parts" | sha256sum -c -
    for part in 01 02 03 04; do
        unzip -p "$prefix-part-$part.zip" "$stem.gz.part-$part"
    done > "$work/image.gz"
    archive="$work/image.gz"
fi
test "$(wc -c < "$archive")" -eq "$gzip_size"
printf '%s  %s\n' "$gzip_sha" "$archive" | sha256sum -c -
gzip -dc "$archive" > "$work/image"
test "$(wc -c < "$work/image")" -eq 67108864
printf '%s  %s\n' "$image_sha" "$work/image" | sha256sum -c -
mv -n -- "$work/image" "LapisLab/images/$stem"
test "$(wc -c < "LapisLab/images/$stem")" -eq 67108864
printf '%s  %s\n' "$image_sha" "LapisLab/images/$stem" | sha256sum -c -
K440_PREPARE
```

## Explicit fetch first

Read-only device checks and dry run. Require `Preflight OK; NO WRITE`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k440-explicit-fetch-a.img 7f168c20d553450c95b3679da3e4dd347794068ebe067cd457f70340419538f2'
```

Interactive flash. Paste this line by itself. Type
`FLASH-BOOT-A-WITH-RECOVERY` only when its checks pass.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k440-explicit-fetch-a.img 7f168c20d553450c95b3679da3e4dd347794068ebe067cd457f70340419538f2'
```

Independent complete readback before reboot. Require `boot_a: OK`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 7f168c20d553450c95b3679da3e4dd347794068ebe067cd457f70340419538f2 | /system/bin/sha256sum -c -'
```

Reboot manually, choose iOS with Volume Up, wait about two minutes for
the diagnostic, then try unlock and Home Screen swipes. Record times
and visible behavior. After returning to Android collect first.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K440-FETCH'
```

Interactive stock restoration. Paste by itself. Type
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 7f168c20d553450c95b3679da3e4dd347794068ebe067cd457f70340419538f2'
```

## Separate presentation control

First require the full stock readback at the end of this page. Prepare
the presentation image using the earlier download block. Then run its
read-only checks and dry run.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k440-presentation-a.img 624d08df01dc09ed9751dd087b776c58001f5982c980ecabdbeae620558b5d33'
```

Interactive flash. Paste by itself and enter
`FLASH-BOOT-A-WITH-RECOVERY` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k440-presentation-a.img 624d08df01dc09ed9751dd087b776c58001f5982c980ecabdbeae620558b5d33'
```

Independent complete readback before reboot.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 624d08df01dc09ed9751dd087b776c58001f5982c980ecabdbeae620558b5d33 | /system/bin/sha256sum -c -'
```

Reboot manually, choose iOS with Volume Up and watch from boot through
at least the first two minutes. Look for the colored block alternating
between upper-left and lower-right twice. Note intermittent versus
sustained patterns. Return to Android and collect the separate log.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K440-PRESENT'
```

Interactive stock restoration. Paste by itself and enter
`RESTORE-STOCK-BOOT-A` when prompted.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 624d08df01dc09ed9751dd087b776c58001f5982c980ecabdbeae620558b5d33'
```

## Independent stock verification after either restore

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

Attach the fresh K440 logs to the private conversation. Keep them out
of Git.

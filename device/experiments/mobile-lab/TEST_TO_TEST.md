# Verified direct test-to-test transition (mobile kit update)

The default `flash-test.sh IMAGE EXPECTED_SHA256` and `--dry-run` still require verified stock boot_a. The optional `--from-sha256 PREVIOUS_SHA256` requires a lowercase full known previous digest, and compares all 64 MiB of current boot_a both before confirmation and immediately before writing. K449 Late, Active and Allocator are built-in known previous hashes from the verified artifact manifest. Stock is also recognized. Future successful full readbacks are recorded in a private `.verified-test-sha256` receipt beside the script; only its exact digest is recognized. This allows repeatable future transitions without trusting a hash obtained from an arbitrary unknown boot image. Do not edit the receipt or use an observed unknown hash to bypass the check. If a historic image is not recognized, use existing verified stock recovery and then the default stock-only workflow.

Both flags may be supplied in either order ahead of the positional arguments. Duplicate flags/missing hashes are rejected. The read-only dry run prints verified previous, target and stock digests, leaves the receipt untouched, and performs no write. The actual write has all the existing device, ROM, boot-complete, slot, partition path/capacity, target path/hash/size, stock backup, recovery-host confirmation and private staged copy checks. The post-confirmation full hash must still match the explicitly selected previous image. Any unsuccessful write or full readback triggers automatic verified **stock** rollback; the previous experimental image is not used for rollback. If rollback fails, stop before reboot and use the independent recovery host. No boot_b write or automatic reboot.

## 1. Update only the flashing script in Termux

Download `lapislab-test-to-test-update.zip` into Android Downloads through the private conversation. It contains the updated script and the new complete script manifest. ZIP length 1885 bytes, SHA-256 `f5715fed7f20c53ee9fb58ed38f61680a52080f4c8bbe0398d0114c3d45c8b75`. The update runs without root, verifies exact old or already updated script, verifies all unchanged installed scripts, keeps backups in a new directory and atomically replaces the individual files. No phone partition writes. If the archive or any script differs from the verified kit, the block stops and preserves the installed files.

```bash
bash <<'LAPIS_UPDATE'
set -euo pipefail
S="$HOME/.lapislab-v1"
Z=/sdcard/Download/lapislab-test-to-test-update.zip
test -d "$S"
printf '%s  %s\n' f5715fed7f20c53ee9fb58ed38f61680a52080f4c8bbe0398d0114c3d45c8b75 "$Z" | sha256sum -c -
work=$(mktemp -d "$S/.flash-update.XXXXXX")
trap 'rm -f "$work/flash-test.sh" "$work/SHA256SUMS"; rmdir "$work"' EXIT
unzip -p "$Z" flash-test.sh > "$work/flash-test.sh"
unzip -p "$Z" SHA256SUMS > "$work/SHA256SUMS"
printf '%s  %s\n' ff080635a875a9297d2eb25305dc04ba94e19e5b7de4a7c1c2be00b3359289f5 "$work/flash-test.sh" | sha256sum -c -
sh -n "$work/flash-test.sh"
old=$(sha256sum "$S/flash-test.sh"); old=${old%% *}
case "$old" in
  7fdb4280d9f80374b12bb07fcf395ce637d8c6401e503e66399fbd907955e65f|ff080635a875a9297d2eb25305dc04ba94e19e5b7de4a7c1c2be00b3359289f5) ;;
  *) printf 'Installed flash script has an unexpected hash; stop.\n' >&2; exit 1;;
esac
awk '$2 != "flash-test.sh"' "$work/SHA256SUMS" | (cd "$S" && sha256sum -c -)
backup=$(mktemp -d "$S/.flash-backup.XXXXXX")
cp -p "$S/flash-test.sh" "$backup/flash-test.sh"
if [ -f "$S/SHA256SUMS" ]; then cp -p "$S/SHA256SUMS" "$backup/SHA256SUMS"; fi
chmod 700 "$work/flash-test.sh"
mv -f "$work/flash-test.sh" "$S/flash-test.sh"
mv -f "$work/SHA256SUMS" "$S/SHA256SUMS"
(cd "$S" && sha256sum -c SHA256SUMS)
printf 'Mobile kit updated. Previous script backed up at %s\n' "$backup"
LAPIS_UPDATE
```

If `unzip` is missing, use Termux `pkg install unzip` before the update. Keep the separately verified stock image on an available independent fastboot host and a data cable. Android/Termux cannot recover a failed Android boot. Follow the [independent recovery checks](README.md#independent-recovery) before any flash. The stock SHA-256 is `93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`, size 67108864. Confirm fastboot reports `lapis`, slot `a`, boot_a size `0x4000000` on the separate host. Do not change slots.

## 2. K449 Late → K449 Active

The owner reports that the currently installed image is K449 Late, and its capture has already been collected. Prepare Active from the full gzip or four ZIP parts using the [existing K449 archive preparation block](../ui-k449-provenance/mobile.md). No images were rebuilt. Verify both device and direct preflight first; require `Preflight OK; NO WRITE` and the exact previous/target digests.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 4fdf20597ae022af626cebc6a46bc0e02958a98dd13ff64a988005437ddc4034 /sdcard/Download/LapisLab/images/k449-active-a.img 3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064'
```

Paste the interactive command separately; type `FLASH-BOOT-A-WITH-RECOVERY` only after checking the displayed hashes and independent recovery availability.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 4fdf20597ae022af626cebc6a46bc0e02958a98dd13ff64a988005437ddc4034 /sdcard/Download/LapisLab/images/k449-active-a.img 3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064'
```

Independently verify boot_a before the manual reboot. Require `OK`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064 | /system/bin/sha256sum -c -'
```

Manually reboot and select iOS. Repeat the Late observation schedule (75–105s Lock Screen/brightness, 105–135s unlock, 135–165s Home swipes, 165–195s Settings if possible, 195–220s Control Center if possible). Return to Android by 230s, capture before another flash.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K449-ACTIVE'
```

Send the fresh private capture and physical observations. Leave Active installed for the next explicit transition if the phone has booted Android normally.

## 3. K449 Active → K449 Allocator

Prepare Allocator using its existing exact archive reconstruction block in the [K449 mobile instructions](../ui-k449-provenance/mobile.md). Verify the read-only checks independently again after returning to Android.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run --from-sha256 3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064 /sdcard/Download/LapisLab/images/k449-allocator-a.img 851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934'
```

Paste separately, confirm as above.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --from-sha256 3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064 /sdcard/Download/LapisLab/images/k449-allocator-a.img 851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934'
```

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934 | /system/bin/sha256sum -c -'
```

Manually select iOS after verified readback and reboot. Leave the phone running for 185–200s (available results after timeouts are still useful). Return to Android and collect the fresh capture before restoring.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K449-ALLOCATOR'
```

Both direct transitions and full independent readbacks were verified by the owner during K449 hardware tests. Allocator remains installed in Android. For successful future experiments continue with the verified previous-image hash; stock restoration is optional when returning to the stock baseline. If intentionally restoring, paste interactive restore alone and confirm with `RESTORE-STOCK-BOOT-A`.

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934'
```

```bash
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'printf "%s  /dev/block/by-name/boot_a\n" 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 | /system/bin/sha256sum -c -'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
```

If either test write fails and automatic stock restoration is verified, the next attempt must use the default stock-only dry-run and flash, without the previous experimental hash. If rollback cannot be verified, do not reboot. Use the independent fastboot host recovery procedure when necessary. Every command above uses an absolute path, and none relies on a variable surviving reboot.

## Validation

Host test `python3 device/experiments/mobile-lab/test-flash.py` exercises the actual entry point and shared image, digest, staging, write and recovery routines against temporary regular files. Android-only identity/TTY and device paths are simulated. It covers stock dry-run/flash, default rejection from experiment, known direct dry-run/flash, invalid and wrong expected source, arbitrary unknown exact current hash rejection, malformed/incorrect target, identity failure, changed source after confirmation, confirmation rejection, stock backup error, partial write and verification mismatch restoring stock, rollback failure, and future verified-receipt transition. All tests preserve simulated boot_b. No Android flash or reboot was attempted.

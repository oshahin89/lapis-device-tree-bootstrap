# Lapis mobile test kit (OS4.0.11.0.XPPMIXM, slot A only)

## Current direct-transition update

The stock-only default remains in effect. With the updated flashing script,
`--from-sha256 PREVIOUS_SHA256` permits a direct test-to-test transition
only from a known image with a matching complete boot_a readback. The
same interactive confirmation, independent recovery prerequisites,
verified stock backup, and stock rollback remain required. See
[the mobile update and exact K449 transition commands](TEST_TO_TEST.md).
Existing instructions below document the original stock-based workflow.

**Preparation only. K436 has not been flashed. Do not flash while travelling
unless a separate working fastboot host, compatible cable, and a verified
stock image on that host are available. Wait for the owner's go-ahead.**
Android/Termux cannot recover a phone on which Android does not boot.

Validated on lapis: Android 17 boot complete, Magisk granted to the installed
Termux app UID, /system/bin/sh and Toybox available, boot_a resolves to
/dev/block/sdc38, boot_b to /dev/block/sdc69, and the SWEETLOG source is the
107374182400-byte /dev/block/sdc92. Both boot partition hashes were read;
only the known full boot_a stock hash is relevant. The temporary failure
tests did not write partitions. No root configuration was changed.
Scripts are installed in Termux's private HOME under .lapislab-v1; a
SHA256SUMS manifest beside the scripts was verified on the phone. They
are invoked through /product/bin/su and /system/bin/sh, not executed off
shared storage. The Termux UID was able to obtain root; the real interactive
confirmation was deliberately not accepted. USB preflight verified the
bad-digest and no-TTY failures, the already-stock restore, a read-only
4198400-byte PRECHECK-NOT-K436 SWEETLOG, and a sanitized report. That
PRECHECK log is not a K436 result.

| Public-to-local Android Downloads path | bytes | full SHA-256 |
|---|---:|---|
| LapisLab/stock/boot_a-stock-OS4.0.11.0.XPPMIXM.img | 67108864 | 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90 |
| LapisLab/images/k436-centered-lodsa.img | 67108864 | 2b645108399d37942600a04cf7abeb1c302ca67c64d99cde4656d5ad1b787159 |

## Termux on the phone

Termux can export LD_PRELOAD and LD_LIBRARY_PATH for its own binaries.
Before invoking Android's Magisk su, remove both for that invocation only.
Direct su failed on the phone when Android's linker rejected
libtermux-exec-ld-preload.so. The owner verified root, check-device.sh,
and flash-test.sh --dry-run with the cleanup below on Android 17,
OS4.0.11.0.XPPMIXM, slot _a: both image hashes matched and the dry run
printed `Preflight OK; NO WRITE`. No experimental flash or reboot followed.

Define these variables and run the **read-only** checks first:

    S="$HOME/.lapislab-v1"
    I=/sdcard/Download/LapisLab/images/k436-centered-lodsa.img
    K=2b645108399d37942600a04cf7abeb1c302ca67c64d99cde4656d5ad1b787159
    env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c id
    env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c "/system/bin/sh '$S/check-device.sh'"
    env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c "/system/bin/sh '$S/flash-test.sh' --dry-run '$I' '$K'"

Only once the owner authorizes, a separately verified recovery host is
available, and those checks pass, run the following from interactive
Termux. It requires typing FLASH-BOOT-A-WITH-RECOVERY; it does not reboot.
The script hashes all 64 MiB after the write. Independently hash it again
and compare against K before attempting the usual physical iOS boot:

    env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c "/system/bin/sh '$S/flash-test.sh' '$I' '$K'"
    env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c "sha256sum /dev/block/by-name/boot_a"

During iOS, record approximate times relative to boot for the first visible
Lock Screen, attempted unlock/swipes, any flicker/Apple-logo recurrence and
return to Android. Note usable Home Screen/Settings and charger state. Once
back in Android, reopen Termux, define S/I/K again, and capture the new
log before restoring. The read-only extraction is exactly 1025 consecutive
4096-byte blocks starting at block 26213375 of /dev/block/sdc92. The script
requires the SWEETLOG header and exact size and prints a unique filename and
SHA-256. Use that fresh filename for the report. Do not confuse it with
the existing PRECHECK file.

    env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c "/system/bin/sh '$S/collect-sweetlog.sh' K436"
    env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c "/system/bin/sh '$S/restore-stock.sh' '$K'"
    env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c "/system/bin/sh '$S/check-device.sh'"

Restore requires typing RESTORE-STOCK-BOOT-A if the expected test is
installed. Verify boot_a returns 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90.
Unexpected boot hashes, ROMs, slots or changed mappings abort rather than
guess. Never use a different partition or switch slots for this kit.

    LOG='/sdcard/Download/LapisLab/logs/REPLACE-WITH-NEW-K436-FILENAME.bin'
    env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c "/system/bin/sh '$S/collect-report.sh' K436 '$I' '$K' '$LOG'"

Attach the new log and report in the owner's private Dot chat only. The
raw file is under the mobile 5 MiB document limit. If the attachment picker
rejects .bin, wrap the raw log losslessly as gzip + base64 text from
Termux. This is encoding, not encryption. Verify the text is at most
5 MiB before uploading (check output of wc); decode and verify the raw
SHA-256 reported by the script before analysis. Keep the raw local file:

    TXT="${LOG}.gz.b64.txt"
    (set -C; gzip -c "$LOG" | base64 > "$TXT")
    wc -c "$TXT"

If Termux lacks access to Downloads, use Android's file picker for the
original or enable Termux's storage access only with the owner's approval.
Do not share the raw log publicly.

## Independent recovery

With Android running, Termux can restore stock through the script above.
When Android fails, neither this phone's Termux nor a copy stored only on
this phone is a recovery path. The normal fallback is a separate Linux
computer, bootloader mode (power + volume down from off on this handset),
a data cable, and the exact stock boot image already on that computer.
Fastboot is installed on the development host; the off-phone stock copy
there passed SHA-256. Bootloader reports unlocked from Android. A live
fastboot session or restore was not exercised: the phone stayed in Android
as requested. Before relying on another host, verify it detects the device
with fastboot devices, reports product lapis and current slot a, and can
read the off-phone original copy's 64 MiB length and SHA-256. A second
Android with USB OTG and a trusted fastboot host app might substitute, but
that path was not tested. Standalone recovery on lapis was not verified.

If a separately validated fastboot host is used for recovery, check
fastboot getvar product, fastboot getvar current-slot and
fastboot getvar partition-size:boot_a before restoring; the expected
values are lapis, a and 0x4000000. Only flash the independently verified
matching stock file to boot_a; never use flash-all, erase, set_active, or
relock. After returning to Android, confirm the full readback with
check-device.sh. If detection, identity or any hash differs, stop.

## Off-site transfer and build availability

The host accepted a remote Dot attachment, and its existing
codex-remote-boot.service was active. That verifies current access, not
access after power loss, sleep, lockout, or the network going down. No
host settings were altered. Private chat attachment is the proposed
small-log return path; its Android file-picker behavior for .bin was not
tested. For future 64 MiB images use an owner-only, authenticated storage
folder (e.g. the owner's Drive with Restricted access and no public link)
plus the exact SHA-256 in the private conversation. An off-network
download was not tested. No new account, folder share, public endpoint or
upload was created. Confirm the service/folder and permissions before
automating uploads; do not use GitHub as binary storage. For every future
build record its filename, size, SHA, private download instructions,
rollback stock SHA, test criteria and full readback check.

K436 retained nine isolated processes and adds five centered cases (17
total) alongside original corner cases. Expected center patterns:
constant 1=3400; runtime 0/1/2=3000/3400/3800; linear 1.5=3600.
First pixel of the original corner controls is predicted to be
2c00 / 2800,2c00,3000 / 2e00 respectively; interior controls distinguish
a boundary artifact from bad sampled content. See the [K435 hardware
matrix and next decision](../ui-k435-lod-controls/K435-result.md).

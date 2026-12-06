# Lapis iOS 27 track: plan (started 2026-11-29)

The iOS 16 state is frozen at git tag `ios16-final` (iPhone X iOS 16.7.16 userland,
xnu-8796 on the ios-sweet → topaz base, working speaker audio, mic probe v10 on
`boot_b`). Nothing there is removed. The iOS 27 work is a new kernel base next to it.

## Why iOS 16 stopped being the ceiling

- iOS 17 and later support only arm64e devices, which use pointer authentication.
  iOS 27 runs on the iPhone 11 and newer. Lapis has Cortex-A78/A55 cores (ARMv8.2),
  and ARMv8.2 has no PAC.
- [hakios-xnu-kernel](https://github.com/oosexgang/hakios-xnu-kernel) solved this. On
  2026-10-31 it booted Darwin 26.6.2 to the home screen, and later Darwin 27.2 (24B119,
  iPhone12,1 files), on a Snapdragon 780G with the same no-PAC cores, from RAM and drawn in
  software:
  - the kernel is `xnu-12377.121.6`, Apple's newest public source (Darwin 26). They run
    the Darwin 27 user space on it;
  - `arch/arm64/tools/pacstrip.c` rewrites the PAC instructions of the dyld shared cache and
    Mach-Os to plain arm64, then recomputes the page hashes of each CodeDirectory;
  - `darwin/tools/fips26.py` stores the HMAC of the rewritten corecrypto in place of Apple's;
  - the overlay's `osfmk/arm64/a64emu.c` emulates what is left, and `kern_machdep.c` runs
    arm64e processes as arm64.
- Licences: the kernel overlay and patches are APSL-2.0, and the tools and docs are MIT
  (`NOTICE.md`). We can use them with attribution, unlike ios-sweet/topaz, which have no
  licence.
- Their MediaTek repository (`xnu-kernel-mtk-helio`, MT6768) is still on xnu-8796 and
  iOS 16.5. Only the Qualcomm line runs Darwin 26/27.

Reference clones (gitignored): `reference/hakios-xnu-kernel`,
`reference/xnu-kernel-mtk-helio`.

## Userland: iOS 27.2.1 (24B156), iPhone12,3 / iPhone12,5

The user downloaded `iPhone12,3,iPhone12,5_27.2.1_24B156_Restore.ipsw` (11.2 GB,
`~/Downloads`). That is the iPhone 11 Pro and 11 Pro Max on A13, the same chip family as
the iPhone12,1 files hakios boots. The 11 Pro Max panel (1242×2688 OLED) is closer to the
lapis panel than the iPhone 11's. The two big dmgs are `.dmg.aea`, Apple Encrypted Archive.
`darwin/tools/aea.py` and `ipsw` handle them, but the keys have to be fetched.

## What is not published, and what we already have instead

| hakios piece | Status | Lapis replacement |
| --- | --- | --- |
| Resident loader for Renoir, payload tool | not published (`darwin-renoir`) | our LK → dual image → shim → `mkpayload` path (`tools/lapis_dual_image.sh`) |
| User-space root tree | not published | our root tooling (`tools/ios-sweet/mkiosroot.sh`, `sweet-root-tweaks.py`, `tools/lapis_iosroot_tweak.sh`), redone for 27 |
| UEFI / Mu-Silicium | Qualcomm only | not needed: LK starts our shim |
| Qualcomm drivers (SPMI keys, GENI SPI, MDSS, ADSP) | n/a on MTK | our MTK drivers (below) |

Boot protocol: their kernel keeps the 608-byte pre-12377 `boot_args` layout
(`arch/arm64/boot/src/xnu.h`). That is the layout our shim already writes for xnu-8796.
The kernel also wants `/chosen/darwin-board` (the board row), a 64-byte entropy seed and,
optionally, the return-to-loader hook. These go into `tools/lapis_mkadt.py` and the shim.
The ADT is built from the iPhone12,5 `DeviceTree.bin` (their `mkidentity.py` is the model).

## Drivers to carry over (iOS 16 → hakios driver framework)

| Function | Lapis today | Target in hakios |
| --- | --- | --- |
| Framebuffer | LK framebuffer | `MiniIOMobileFramebuffer` with the board `fb-base` |
| Root storage | shim `ufsinit.c` + XNU `sweet_ufs` (MTK MPHY) | their APFS (`fs/apfs`) over our UFS driver |
| Touch | NT38771 over SPI3, `0x2B400`, 108-byte big-endian reports | `drivers/board/input.c` client |
| Keys | MT6363 over PMIF (shared SWINF 2, mutex) | `buttons.c` backend |
| Backlight | DCS 0x51 over DSI0 VM_CMD | `backlight.c` (`type = "dcs"` is MDSS-specific; add MTK DSI) |
| Speaker | AFE DL0 → I2S4 → TFA9865, HAL plug-in | `audio.c` and `components/` sound plug-in |
| Haptics | AW86927 on I2C2 (8-bit DATA_PORT stores) | `haptic.c` |
| CPUs | PSCI; big cores slow after LK (`cpus=4`) | `cpufreq` off at first, `cpus=1` then 4 |
| Mic | v10 probe: AFE tone OK, codec path silent | after the base works |

## Order of work

1. **Toolchain (this PC).** Install `gawk bison flex m4 autoconf automake libssl-dev
   zlib1g-dev` (needs sudo). LLVM 21 is already here with `ld64.lld` and
   `llvm-libtool-darwin`. Fetch the `iPhoneOS16.5.sdk` headers (theos/sdks sparse clone,
   about 233 MB). Build their kernel unchanged for `qemu-virt` and boot it in QEMU
   (`tools/qemu-kernel.sh`), which proves the toolchain without the phone. A macOS CI job,
   like `xnu-lapis.yml`, is the fallback.
2. **IPSW.** Decrypt and unpack 27.2.1 (`darwin/tools/unpack.sh`, `aea.py`), then run
   `pacstrip cache` over the dyld cache, `fips26.py`, and an a64 census of what is left.
3. **Lapis board package.** Write `board.dts` / `soc.dtsi` for MT6878 from the live FDT
   (`/sys/firmware/fdt`): GICv3, cores and MPIDR, PSCI, framebuffer, I/O window.
4. **First phone boot.** Kernel only, `cpus=1`, every feature off, through our shim from
   `boot_b` (dual image, Android stays the default). Goal: the kernel log reaches the board
   row and the framebuffer.
5. **Userland from RAM**, as hakios did, then from a UFS partition through our UFS driver
   (RAM size and budget per `Documentation/ram-budget.md`).
6. **Drivers** in the order touch, keys, backlight, speaker, haptics, then mic and GPU.

Each phone flash still needs the user's OK, Android stays the default boot, and
`device/hyperos4_readback/boot.img` remains the recovery image.

## Progress

- **2026-11-29, step 1 done on macOS CI.** `.github/workflows/lapis-xnu27.yml` builds
  hakios-xnu-kernel at `62e09f85` (`xnu-12377.121.6` + 278 overlay and patch files) with
  Xcode 16.4's iPhoneOS 18.5 SDK. Run 46247611868 succeeded and produced
  `mach.development.bcm2837` (20 MB arm64 Mach-O, qemu-virt board only). Local copy:
  `artifacts/.xnu27-build/`.
  - Host tools the runner needs on top of the image: `gawk llvm lld python@3.12 xz`,
    autotools, `bison flex m4`. GNU coreutils must stay off PATH because the build uses BSD
    `stat -f`.
  - In QEMU (`tools/qemu-kernel.sh`, hakios `loader.efi` built locally with clang 21 and a
    placeholder identity, TCG) the kernel prints `Darwin Kernel Version 12377.121.6`, loads
    the AMFI and Sandbox stand-ins, brings up `MiniIOMobileFramebuffer` and one CPU, and stops
    at "Waiting on … IOMedia … Apple_HFS". That is the expected stop with no root image.
- Next: step 2 (decrypt and `pacstrip` the 27.2.1 IPSW) and step 3 (the MT6878 board package).
- **2026-11-29, step 2 done (offline, on this PC).** `tools/lapis27_unpack.sh` (after hakios
  `unpack.sh`, using `aea.py` instead of `ipsw`) unpacked `iPhone12,3,iPhone12,5_27.2.1_24B156`
  for board `d431ap` into `~/ios27`: rootfs 16 GB, SystemOS cryptex 7.1 GB, AppOS 22 MB,
  `DeviceTree.im4p`, `var.skel`. Host needs: `7zip` (26.00), `libssl-dev`, python
  `cryptography`, `liblzfse1`. AEA keys come from Apple's public fcs-key URL.
  - The shared cache has 4,759 images and 934.6 M instruction words. `pacstrip census`
    counted 34,277,001 rewritable PAC instructions: 6.95 M RETAA/B, 8.41 M BLRAA/B,
    15.76 M PAC/AUT register forms, 2.0 M XPAC, 0.86 M BRAA/B, and the rest. Another 14.3 M
    hint-space PAC stay as NOPs.
  - `pacstrip cache ~/ios27/dyld-strip` (1 m 54 s) left 0 rewritable instructions and
    rebuilt 372,711 page hashes in 80 CodeDirectories.
  - Left over for the EL0 emulator: 789,705 words. 761,689 are Apple AMX (Accelerate,
    3D/vision frameworks); the others are 1,130 FJCVTZS (JavaScriptCore), FCMA 25,270,
    SHA3/SHA512 about 1,420, FHM 180, RCPC2 9, and one LDRAB with no LDR form.
  - `fips26.py` has only 26.6.2's values ("the stored value is not in this cache"). For
    27.2.1, read `In variable` and `MAC generated` from the first boot's `cc_fips_test` log and
    pass them as `fips26.py DIR STORED COMPUTED`, or leave the `fips` boot task out for
    the first boots.
- Next: step 3, the MT6878 board package (needs the phone on adb for `/sys/firmware/fdt`).
- **2026-11-29, step 3 done.** The device package is `device/xnu27/lapis/{board.dts,soc.dtsi}`,
  built from the phone's live tree:
  - GICv3: distributor `0xc000000`, redistributors `0xc040000`/`0x200000`;
  - 8 cores, core-shift 8, small cores `0x0f`, PSCI `smc`;
  - UFS `0x112b0000`, framebuffer `0xfd72f000`, I/O window `0x0c000000`+`0x14000000`;
  - RAM 11.7 GB (MemTotal); no features yet.

  `tools/boards.py check` passes. CI run 46250056738 built the kernel with
  `HAKIOS_DEVICES=device/xnu27`, and its board table has 2 boards (lapis, qemu-virt).
- Next: step 4. Teach `tools/lapis_mkadt.py` and the shim the hakios loader's device tree:
  `/chosen/darwin-board`, `random-seed`, `/cpus` with `psci-method` and `small-core`, and
  `/arm-io` with the `arm,gic-v3` node and `redistributor-stride` (`arch/arm64/boot/src/devicetree.c`,
  `platform.h`). Then a kernel-only boot from `boot_b` with `cpus=1`.
- **2026-11-29, step 4 ready.** Our boot path boots the new kernel:
  - `tools/lapis27_mkadt.py` writes the device tree hakios's loader builds (`run.c`): identity
    from the IPSW's `DeviceTree.d431ap.im4p` through hakios `mkidentity.py` (iPhone12,5, t8030,
    1242x2688@3x), `/chosen` with `darwin-board = "lapis"`, random-seed, NVRAM image and unit
    identity, `/cpus`, and `/arm-io` with the GICv3. `--qemu` swaps in QEMU virt's GIC, PSCI and
    timer.
  - The unchanged xnu-12377 Mach-O goes through `mkpayload.py` and the shim; it needs no chained
    fixups.
  - Shim changes: `-v` in the payload's command line gives `v_display = 0`, as the hakios loader
    does (otherwise the kernel hides its text); `SHIM_DEFS=-DLAPIS_QEMU` skips the MediaTek UFS
    SiP call. `qemu_shim.py --save ADDR:SIZE` dumps guest memory.
  - In QEMU (shim → kernel), the screen shows the whole verbose log: GICv3 found, NVRAM parsed,
    `platform "D431AP"`, the AMFI and Sandbox stand-ins, `MiniIOMobileFramebuffer: display
    1242x2688 on a panel of 1280x2772`, then "Waiting on … IOMedia". No panic.
- First phone image: `artifacts/.xnu27-k1/k1.img` (dual: Android default, Vol-up = xnu-12377,
  kernel only, `cpus=1`, every feature off, `-v console_screen=1`), sha256 `7a1f4b57…`.
  Expected on the phone: the same log on the panel, ending at "Waiting on … IOMedia".
- **2026-11-29, k1 on the phone:** after the shim's blue screen the panel went black with no
  text. The same image runs on QEMU cortex-a76 and cortex-a55 to "Waiting on IOMedia", so the
  problem is specific to the hardware. RAM reservations do not overlap the window, and `dual.c`
  already stops the TOPRGU watchdog. To see the log on the phone, `tools/lapis_shim/xnuwatch.c`
  (in progress, not yet on the phone):
  - patches the kernel's `XNULDRST` slot with a return stub that draws an early exception's
    registers and log;
  - finds `XNULIVE!` and starts cpu1 with PSCI CPU_ON to draw the heartbeat and the log's tail on
    the lower half every 4 s, after `DC CIVAC` (it also cleans the framebuffer, in case the
    kernel's console sits in write-back lines).

  QEMU could not test the watcher (with `--smp 2` QEMU's PSCI conduit is not the `smc` the shim
  uses, so cpu1 stayed off); on the phone the shim's `smc` CPU_ON is proven (tcpu).
  Next: build k2 with this shim and flash it.
- **2026-11-29, the kernel runs on the phone (k7).** k1–k6 ended on a black screen.
  - The cause of the black screen is still open: mapping the framebuffer Normal-NC (k5,
    `device/xnu27-patches/apply.py` edit 1) did not bring the text back. Watchers on cpu1/cpu4
    never drew, even though PSCI CPU_ON returned 0.
  - k7 adds `lapis_line_mark` (apply.py edit 2): `vcputc_options` counts every line the video
    console is given and draws one square per line in the lower third (green, every 10th red,
    every 50th yellow).
  - In QEMU the run ends at **150** squares: 140 ktriage, 141 mbinit, 142 aio, 143–144 dlil_init,
    145 ifnet_attach lo0, 146 fsw, 147 MiniIOMobileFramebuffer display 1242x2688 on 1280x2772,
    148 panel scan, 149 "Waiting on … IOMedia", 150 "GenericARMPE: all started".
  - **On the phone: 2 yellow, 12 red, no third yellow: 140–149 lines.** So xnu-12377 boots on
    lapis through VM, IOKit, NVRAM, AMFI/Sandbox stand-ins and BSD init, to within ten lines of
    the root wait. Its text is drawn somewhere we do not see, while plain stores to the same
    mapping show.
- **2026-11-29, timers fixed (k9): the kernel runs normally on the phone.**
  - k8 added a 2 s `lapis tick` thread_call (apply.py edit 3). The squares stayed at 149, so timer
    interrupts were dead on the phone while QEMU ticked.
  - Cause: hakios's GICv3 setup (`arch/arm64/kernel/gic_v3_irq.c`) ends interrupts with
    `ICC_EOIR1_EL1` alone but never sets `ICC_CTLR_EL1.EOImode`. LK/GenieZone leave it at 1, so the
    first timer interrupt was never deactivated and none followed; QEMU resets it to 0.
  - apply.py edit 4 clears EOImode, as Apple's `pe_fiq.c`, the iOS 16 SWEET port and Linux do. It
    also writes `GICD_CTLR` ARE_NS | EnableGrp1A | EnableGrp1, as Linux does.
  - k9 on the phone: the squares keep growing past 150.
  - Still open: the kernel's console text does not show on the panel, though plain stores through the
    same mapping do.
  - Next: a root for iOS 27.2.1 (RAM disk first, as hakios did, then UFS).
- **2026-11-29, root images.** On this PC, with `gawk bison flex m4 autoconf automake
  libplist-dev`, the iPhoneOS 16.5 SDK (theos/sdks sparse clone, `reference/sdks`) and ldid
  built from ProcursusTeam/ldid (`reference/ldid`):
  - a local hakios kernel build gives `xnu-clang`. Its `exporthdrs` step needs `uuid-dev`, which
    the userland does not need;
  - `inj26.sh` built 18 arm64e libraries and the HakiosAudio plug-in. 24B156 has no SpringBoard
    addresses, so those hooks are left alone;
  - `root26-darwin.sh` built `root26-darwin.apfs`, `flashboot.apfs` and 594 launchd jobs (`~/ios27`).
    No board firmware;
  - `mkimage26.py --prune` builds the system image.

  The system image (~3 GB) cannot ride in the 64 MB `boot_b`, so the root will be on UFS: the user
  agreed to overwrite the iOS 16 root on `iosroot` (`sdc92`, LUN 2, 4 KiB blocks).
  - hakios's `ufs.c` cannot be used as is: it takes partitions from the UEFI loader's page, and its
    native mode checks the GPT through the loader's mailbox, which a second core would have to serve.
  - Plan: a small lapis block driver on hakios's own `ufshc.c` (`ufshc_probe` with an offer the
    shim describes: controller `0x112b0000`, a DMA area, the shim's UTRL; `ufshc_set_luns`,
    `ufshc_switch_in`, `ufshc_read`), exposing `iosroot` read only for hakios APFS as the root
    (`flashboot.apfs` as md0, `root_apfs=`).
- **2026-11-29 evening, ready for the first UFS boot (the user is away; nothing touched the phone).**
  - Seen on the phone with k10: the console text now shows on the panel ("still waiting for root"),
    once the extra RAM outside the window was mapped Normal non-cacheable.
  - `apply.py` 6: the console goes to the **sweetlog** area at the end of iosroot (the iOS 16
    SWEETLOG format, its last 1025 blocks). ufshc's whitelist allows only WRITE(10) to LUN 2 inside
    that area. Read from Android as before:
    `dd if=/dev/block/sdc92 bs=4096 skip=4193279 count=1025` and
    `reference/xnu-topaz-baseline/tools/sweet-log.py`.
  - The system image `~/ios27/system27-prune.apfs` (4.47 GB, sha in the write log) holds the
    shared cache, the jobs and our libraries, so no cryptexes are needed on the flash (`init.c`:
    "a system image of ours ... only becomes the root").
  - `tools/ios-sweet/mkpayload.py --ramdisk1`: md0 = `flashboot.apfs` (the boot volume, stage0),
    md1 = `root26-darwin.apfs` (the small `/hakios` image), as hakios's loader hands them over.
  - `tools/lapis_dual_image.sh` takes `LAPIS_NO_GPUFW=1` (the two RAM disks pass the Mali firmware's
    fixed offset; the new kernel does not use it yet).
  - **k12** = `artifacts/.xnu27-k12/k12.img`, sha256 `bceb6cba…`. Command line in
    `artifacts/.xnu27-k12/cmdline.txt`: `lapis_ufs=1 rd=md0 root_apfs=ufs_iosroot`, every driver off,
    `cpus=1`.
- **Tomorrow, with the user:**
  1. `tools/lapis27_write_root.sh`: copy the image onto the phone (`/data/local/tmp`), check its sha
     there, dd it into iosroot, read back and compare.
  2. Flash k12, boot it with Vol-up, return to Android, and read the sweetlog.
  3. The first boot is expected to stop at corecrypto's FIPS self test: take `In variable` and
     `MAC generated` from the log, run `fips26.py ~/ios27/dyld-strip STORED COMPUTED`, rebuild the
     image, and write it again.

### 2026-11-30: k15, the returned log through pstore

- The shim's return screen (`xw_returned`, `tools/lapis_shim/xnuwatch.c`) now writes the whole returned log
  into the ramoops console zone and starts Android from there after 4 s (no reset). Android shows it as
  `/sys/fs/pstore/console-ramoops-0`. That worked first time on the phone (23 KB log).
- Why k12–k14 never reached the root: hakios ufshc's proof TEST UNIT READY came back **in this kernel's own
  list** with response 01, CHECK CONDITION, sense 6/29/02 (UNIT ATTENTION, a reset occurred), and
  `hc_prove` counts any non-GOOD answer as "the controller did not run it from this list". The list was
  then switched back to UEFI's, `lapis ufs: this kernel's list did not go in`, init found no root, and the
  kernel returned after `load_init_program: /sbin/launchd`.
- Fix: apply.py edit 7 asks again (up to 4 times) while the proof's answer is a UNIT ATTENTION in our list.

### 2026-11-30: k16, k17

- k16 (proof asked again): the UFS works -- the second TEST UNIT READY came back GOOD, `/dev/ufs_iosroot` is
  read by the kernel's own driver, block 0 is APFS. Then `exec: SIGKILL to init[1]` (namespace 9 = EXEC,
  code 1 = BAD_MACHO) and `unexpected SIGKILL of init`.
- Cause: hakios links init, stage0, child, var_store with `-static` (lib/libmini, no dyld). Without Apple's
  ld64 on this PC they were linked by ld64.lld, which ignores `-static` and wrote `/usr/lib/dyld` into them;
  md0 has no dyld. The workflow's `mini` job now builds them on macOS with Apple's ld64 (artifact
  `lapis-xnu27-mini`); they went into flashboot-tree and root26-darwin-tree and both images were rebuilt
  (the old ones kept as `*.apfs.lld` in ~/ios27).
- QEMU with the k16 kernel: stage0 mounts md1 on /hakios, init runs and waits for the UFS (none in QEMU)
  and halts. k17 = the same kernel with the new RAM disks.

### 2026-11-30: k17 -- iOS 27's own launchd runs from iosroot

- stage0 mounted md1, init ran, `vfs_switch_root` made `/flash` (iosroot over the kernel's own UFS driver)
  the root, and Apple's `launchd.darwin` ran as process 1 with the dyld shared cache (fsck, mount, seputil).
- It stopped where expected: boot task `fips`, `cc_fips_test` exit -2074, the integrity test's values:
  In variable (STORED) `2C25A61383A05B5AB0F66F8A2AC63C315F0703AF0F6A96FF2745F7448301A6CB`,
  MAC generated (COMPUTED) `A0844111B32F0347BECB60226EC2B980F63EEF9F6CB2B862550EFA87E56B0789`.
- `fips26.py ~/ios27/dyld-strip STORED COMPUTED`: replaced in `dyld_shared_cache_arm64e.21` at 0x39abef8, pages
  re-hashed; the system image is being rebuilt (the old one kept as `system27-prune.apfs.nofips`).

### 2026-11-30: iOS 27 reaches the lock screen

- k17 on boot_b with the FIPS-fixed system image in iosroot (sha ebb6ecec…): Apple logo, bands yellow + 4
  green (page, probe, list in, root read, sweetlog write OK), then the **lock screen** of iOS 27.
- k17's cmdline still has touchscreen=0 buttons=0 cpus=1 sound=0 haptic=0 gpu=0: next is turning the lapis
  drivers back on in xnu-12377.

### 2026-11-30: k18 -- the lock screen's log

- FUA on the sweetlog writes (apply.py 6): the log survives the long Power press. k18's log is the
  lock-screen boot: FIPS `all tests PASSED`, keybag (no Data Protection on /private/var), launchd's cache,
  SpringBoard ("no GPU draws, vibrant views are plain").
- hakios's SpringBoard/UIKit hooks print `found X, expected Y; left alone`: their addresses are 27.2
  (iPhone12,1 24B119); ours is 27.2.1 iPhone12,5. Among them SBLockdownManager _setupActivationState and
  SBSetupManager _setSetupRequiredReason (activation and setup: may matter once the screen unlocks), the
  battery view, Siri's orb.
- The log ended at the lock screen because SpringBoard turns the video console off (disableConsoleOutput)
  and the ring was fed from vcputc_options. Now fed from console_write / console_write_unbuffered (k19).

### 2026-11-30: k19 -- five minutes at the lock screen, logged

- The ring fed from console_write keeps going after SpringBoard: 280 KB, 150 flushes, `lapis tick 148`.
- No crash, no kill, no jetsam in five minutes. Memory: about 5.2 GB available, compressor unused.
- Noise only: lsd's "escape CPU monitor" (1066 lines), bluetoothd restarting with no Bluetooth (19 times).
- hakios's input layer is up and waits for a driver: `hakios: input: touch screen service ..., buttons ...`.
  hakios has ft5x06.c, fts.c, goodix.c feeding drivers/board/input.c; lapis needs its NT38771 (SPI3,
  0x2B400, big-endian 108-byte reports, as on iOS 16) in that place: next.

### 2026-11-30: k20 touch, k21 SpringBoard hooks

- k20 (apply.py 8: NT38771 driver on /dev/hakios-touch, lapisnt=1): firmware loaded (version 2bd4, state a0),
  reports read (ok 15892, 8 bad sums), a swipe up emitted and read by backboardd's injector
  (`sample type 1 ... 38122 64588`, then moves up). Nothing happened on the screen.
- Why: `hakios: SpringBoard: activation NOT replaced, setup assistant NOT replaced`. inj26.sh knows
  SpringBoard's addresses for 23G90 and 24B119 only; ours is 24B156 (27.2.1), and the log's "found" IMPs are
  24B119's exactly (activation 0x2274356b8, setup 0x22757d3fc, long press 0x227922350, battery ones). Without
  the two hooks the unlock launches Setup.app (inject26.c's comment: the software renderer cannot draw it).
- k21: inj26.sh with BUILD=24B119 into ~/ios27/obj-sb24b119, its libhakios-sb.dylib signed ad hoc into
  root26-darwin-tree/lib, root26-darwin.apfs rebuilt (old: root26-darwin.apfs.sb-unpatched). Same kernel.
- k21 (all 24B119 SpringBoard hooks): `activation answered here, setup assistant refused`, battery UI hooks
  ok, long press checked. The same frames as k20 (touch mode 0x1, swaps 7/8) but the Apple logo stays: the
  block inject_sb.c puts on SpringBoard's main queue (1 s, "hakios: battery: SOC=...") never runs, so the
  main thread is stuck from early on. Nothing else happens for 7 minutes.
- k22: only the activation and setup hooks (no battery IMPs, long press, poster, snapshot): to tell which.
- k22 (activation + setup hooks only): the Apple logo again. k23 = k22 + `ustacks=SpringBoard ustacks_at=150
  ustacks_ms=60000 ustacks_count=3 ustacks_threads=1`; symbolized with `tools/lapis27_symdsc.py ~/ios27/dyld
  SLIDE ADDR...` (image + nearest local symbol from the .symbols subcache): SpringBoard's main thread is
  *running* -- 161 s in -[UITextField _initWithFrame:...] -> TIInputModeController (keyboard languages), 221 s and
  281 s in -[UIApplication _firstCommitBlock] / _reportMainSceneUpdateFinished. Not a hang: an activated
  SpringBoard builds the home screen before its first commit, in software on one core, for minutes.
- k24: the same with `--cpus 4` / `cpus=4` (the A55s, as on iOS 16).

### 2026-11-30: k24 -- iOS 27's home screen, touch working

- User-confirmed: k24 reaches the home screen and touch works (swipe up unlocks).
- k24 = build16 kernel (touch driver, apply.py 1-8) + root26-darwin.apfs with libhakios-sb.dylib (activation +
  setup hooks only, 24B119 addresses) + `--cpus 4` / `cpus=4` + lapisnt=1 (+ ustacks boot-args, harmless).
- Next candidates: drop the ustacks args; buttons (Power/Vol via PMIF and GPIO 54, as on iOS 16); brightness;
  battery; the big cores (DVFS); sound; vibration; GPU.
- k25 (build17: apply.py 9, lapis_keys.c; `lapiskeys=1`, cpus=4, no ustacks): user-confirmed Power, Vol+ and
  Vol- work on iOS 27.
- k26 (build18: apply.py 10 battery, 11 brightness; `lapisbattery=1 lapisbl=1`): user-confirmed battery and
  charging work. Brightness does not change (it never worked from iOS on iOS 16 either): set aside for now by the
  user. Vibration postponed to the sound round (hakios's haptic.c is the same AW86927, but its transport is GPIO
  I2C on Qualcomm pins and it is fed by the audio HAL plug-in's Actuator device).
- k27 (build19, apply.py 12 lapis_sound.c, `lapissound=1`): the sink worked end to end (375808 frames fed to
  DL0, amp REV right) but nothing was heard: 0.9 s of Darwin's sound at 14% peak under a 4000/32768 ceiling.
- k28 (build20): ceiling 12000 (`lapissound_ceiling=N`), amp status, a chime on the first start. No sound at all:
  Darwin played nothing -- audiomxd (pid 57) crashed when Settings previewed a ringtone (EXC_CORPSE_NOTIFY,
  restarted as pid 233); the user saw the ringtone choice fall back to the default. 17 processes crashed in all.
- k29 (build21): the chime at the driver's start (`lapissound_chime=1` default), and `systrace=1` (hakios's
  user crash report: registers, slide, message text, stack) to see why audiomxd crashes.
- k29 (`systrace=1`): the user heard the boot chime (the amps' path works); some ringtones play, choppy, some do
  not (iOS 27 fetches newer ones as MobileAssets: no network here; the image is pruned too); keyboard clicks
  silent. systrace=1 logs every failed syscall of every process (36 MB, the ring wrapped): crash reports
  (`userabort: NAME aborts ... called from:`, `usertrap:`) work, the sound part was lost. k27's HAL wrote at
  33112 frames/s for 48000: the audio server keeps up with only ~69% (4 A55s at 2 GHz shared with software
  rendering; the big cores still ~25 MHz). k30: `systrace=1 systrace_name=audiomxd`.
- k30 (`systrace=1 systrace_name=audiomxd`): the boot chime played (`chime, DL0 0x11060330 -> 0x110606b0`), the amp
  status is normal (0x10 0x7e8f, 0x12 0x5109). A ringtone preview started the speakers, then **backboardd**
  aborted: `Assertion failed: (found != slist->end ()), function push_surface, file ogl-context.cpp, line 1309`,
  stack CA::OGL::render_layers -> LayerNode::apply -> ImagingNode::render, nested (the software renderer on the
  Sounds page); Settings and the sound went with it (the choice falling back). Not a fault of the sound path.
  hakios's log line: `-[CAWindowServer _detectDisplays]: found ..., not 16.5's; the window server is left alone,
  and CoreAnimation may take the Metal road`. Sound itself: working, choppy (the audio server at ~69% of real time).
- k31 (build22, apply.py 13 lapis_cpufreq.c; `lapisbig=1`, `--cpus 8`/`cpus=8`): user-confirmed much faster.
  Log: big domain `enable 0 perf 12 hw_state 0x3`, LUT 2600..400; asking LUT 6 (2000 MHz) took (perf 6) -- the
  request, not the enable, was what was missing. Sound still choppy: the HAL still ~33000 frames/s (k27 33112,
  k31 32994) whatever the CPU speed, so not CPU starvation. k32 measures DL0's rate against the kernel clock.
- k32 (build23): DL0 measured against the kernel clock: `10872 frames in 226509 us: 47998 frames a second
  (CNTFRQ_EL0 13000000 Hz)` -- the I2S and the kernel's clock are right. hakios's "6.11 s written at 32798 frames a
  second" is 6.11 s of audio written over ~8.9 s: the HAL plug-in paces itself by mach_absolute_time and
  mach_timebase_info and runs at ~0.683 of real time (13/19.2 = 0.677). k33 adds device/xnu27-userland/tbprobe.c
  (built like rwtouch, run from rc.jobs) printing mach_timebase_info and the ticks across sleep(2).
- k33 (tbprobe): user time is right -- `timebase 1000/13, sleep(2): 26066100 mach ticks = 2.0051 s ... ticks/s
  12999993`. So the HAL's 0.68 is not a clock. hakios's phone had no speaker sink (board/speaker.c "where it
  begins"): this plug-in's real-time pace was never heard on a phone. Its speaker output goes through the iPhone X's
  effects (d22_speaker_general) in audiomxd; Latency and SafetyOffset are 0. No a64emu emulation logged.
  The user also saw SpringBoard/backboardd crash when swiping Settings away (the same push_surface assertion).
  k34: `ustacks=audiomxd ustacks_tname=IOThread ustacks_at=100 ustacks_ms=1000 ustacks_count=120`.
- k34 (ustacks on audiomxd, thread name IOThread matched none): one long playback, `88.74 s written at 33266
  frames a second` (0.693). A fixed ratio over 90 s, not load. 10.67 ms (512 frames) / (10.67 + 4.73) = 0.693, and
  k33's sleep(2) ran 5.1 ms over: suspect every timed wake-up ~5 ms late. ARM coalescing caps at 1 ms (0 for RT),
  but tcoal's idle_entry_timer_processing_hdeadline_threshold is 5 ms. k35: tbprobe measures 200 mach_wait_until
  10 ms waits, ordinary and time-constraint.
- k35 (tbprobe lateness): timers are fine -- real-time thread `late by 0.022 ms on average, 0.010 .. 0.049 ms`;
  ordinary 0.036 ms a minute on (2.6 ms only at boot, under load). Not late wake-ups. k36: the sink logs the HAL's
  writes per stretch (count, sizes, gaps min/avg/max, gaps over 30 ms) to tell short writes from skipped cycles.
- k36 (sink write stats): `HAL writes: 2261, 512..1024 frames (1024 x2114, 512 x147), every 29707 us on average
  (3..69808 us), 937 gaps over 30 ms` -- each 21.3 ms of sound costs the I/O thread ~30 ms. Not the clock, not
  wake-ups (k35): computation. The ratio did not move from 4 cores to 8 at 2 GHz, as if the I/O thread always runs
  on an A55. audiomxd runs the speaker's chains (Library/Audio/Tunings/D431/VAD/d43_speaker_*.austrip) on it.
  tools/lapis27_mkimage.py: mkimage26 --prune with those left out; the system image rebuilt (the one before:
  ~/ios27/system27-prune.apfs.spk).
- Image without the speaker chains (sha 500c20a6…, in iosroot): the same pace exactly -- `53.79 s written at 33321
  frames a second`, writes every 29734 us, 1082 gaps over 30 ms -- and quieter (peak 9%). Not the effects. The rate
  is ~33333 = 100000/3 frames/s, a number, not a load. k37: HakiosAudio built with
  device/xnu27-userland/audio_plugin_clock_log.patch: every 200 cycles the HAL's IOCycleInfo (buffer size,
  mMasterHostTicksPerFrame, mDeviceHostTicksPerFrame vs ours 270.833, output/current sample and host times).
  To put back: ~/ios27/system27-prune.apfs.spk (with the chains), ~/ios27/obj-probe/HakiosAudio.orig.
- k37 (plug-in logging IOCycleInfo): the HAL's own ticks per frame -- `master 500.000 device 500.000 ours 270.833`
  at each start (500 = 24 MHz / 48000: iOS's assumption for the host clock), then its filter wanders 285..328..500
  and never reaches 270.833. Darwin also asked the plug-in for 'clok' and 'cstb', which it did not have.
- k38: device/xnu27-userland/audio_plugin_lapis.patch (on hakios's components/audio/audio_plugin.c, built as in
  inj26.sh line 66): 'cstb' (ClockIsStable) = 1, 'clok' (ClockAlgorithm) = 'raww', plus the clock log.
  The system image in iosroot is still the one without the speaker chains (quieter).
- k38: **the sound is clean (user-confirmed, no stutter).** The HAL: `master 270.833 device 270.833 ours 270.833`
  from the cycles after its start on. The fix is the plug-in's 'cstb' = 1 and 'clok' = 'raww'
  (device/xnu27-userland/audio_plugin_lapis.patch): without them the HAL seeds at 24 MHz and its filter never
  finds a 13 MHz clock. The clock log in the patch can go once the image is rebuilt with the chains.
- iosroot back to the image with the speaker chains (sha ebb6ecec…, the FIPS-fixed one), written 2026-11-30;
  ~/ios27/system27-prune.apfs is that one again (the one without them: system27-prune.apfs.nospk).
- User-confirmed 2026-11-30: with the chains back and k38's plug-in, the sound is clean, right and louder.
  Working on iOS 27 now: UFS boot to the home screen, touch, buttons, battery/charging, speakers, 8 cores (big at
  2 GHz). Open: brightness (set aside), vibration, Settings/Sounds crashes in backboardd's software renderer
  (push_surface), the microphone, the GPU.
- k39 (build25: apply.py 14 lapis_haptic.c, `lapishaptic=1`; sha d09a64ea…): /dev/hakios-haptic for the HAL
  plug-in's Actuator, the AW86927 in CONT mode as on iOS 16. Not tried yet: sent to the user to flash from the phone
  (the user is away; 2026-11-30 evening).
- k39 on the phone (user-flashed, log sent back): `LAPIS HAPTIC: AW86927 ready ... /dev/hakios-haptic`; the lock
  sound played once (0.32 s) and then **no sound at all** for 4 minutes (no HAL start: ringtones silent, the lock
  sound not again); no Actuator write ever. Settings crashed on swipe-away (known). k38 played many times: suspect
  the HAL now holding /dev/hakios-haptic open. k39b = the same kernel with lapishaptic=0, to tell.
- k39b (lapishaptic=0, log from the phone): the same -- one lock sound (0.29 s), then no HAL start at all; so not the
  haptic node. k38 played many times when the user did not lock first: suspect the ring/silent state after a
  lock (system sounds and ringtone previews obey it). k40: tbprobe also logs com.apple.springboard.ringerstate and
  lockstate every 5 s for 4 minutes (when they change).
- k40 (ringer probe; log from the phone): ringer stays 1 (ring) throughout; lock 1/0 follows the locks. Plays work
  at 47181 frames/s (the clock fix holds) through two locks; after the third lock no HAL start at all (no lock sound,
  no ringtones). audiomxd (pid 62) did not crash; Settings did (pid 290) and later ones. k41: ustacks of all
  audiomxd threads every 20 s from 120 s to 320 s, and systrace_name=audiomxd.
- k41 (log from the phone; the user's own finding): **each sound stop is a backboardd crash** -- 6 in one run (pids
  36, 401, 452, 506, 533, 565), each `Assertion failed: (found != slist->end ()), function push_surface, file
  ogl-context.cpp, line 1309`, and `audio: stopped` right after; launchd restarts backboardd and sound comes back.
  audiomxd never crashed. So the sound path is fine; the open problem is CoreAnimation's software (OGL) renderer
  in backboardd: CA::OGL::render_layers -> LayerNode::apply -> ImagingNode::render -> AsynchronousNode::
  retain_surface, nested (Settings' Sounds pages, swiping an app away). hakios's inject_sb logs "the window server
  is left alone, and CoreAnimation may take the Metal road": hakios's 27 path expects Metal in backboardd.
- GPU G1 (device/lapis_ios27_gpu_plan.md): k42 (build26: apply.py 15 lapis_gpu.c, `lapisgpu=1`, ADT with /chosen
  lapis-gpufw from build/gpu/mali_csffw.bin by lapis27_mkadt.py --gpufw, 310 KB ADT; sha 0b717f8f…). Sent to the
  user to flash from the phone. Expect `LAPIS GPU: GPUEB power-on ... GPU_ID 0xb8a31030` and the self-test lines.

## 2026-12-01: G4 (metal=1) paused, k60 = the daily CPU-rendered image

The GPU work (device/lapis_ios27_gpu_plan.md, g4a-g4zt) is paused by the user's call: the other drivers first, the GPU last. metal=1 reaches the lock and home screens on the Mali but transitions stall (memory-bound at 1.3 GHz, first-use compiles); the GPU plan's last section lists what to do when it is taken up again. k60: the g4zt kernel (the GPU clock fix, the diagnostics) with lapisgpu=0 and no metal=1 -- CoreAnimation's CPU renderer, as in g4zf/g4zm where the lock screen, pages and Control Center were smooth (Settings still restarts backboardd, as before the GPU work). The XR conversion and the diagnostics stay in the kernel; they act only with metal=1.
- k61: lapis_cpufreq.c asks the big domain for LUT 0 (2600 MHz; k31-k60 LUT 6, 2000 MHz), and a thread steps it down by the battery's temperature (lapis_battery.c exports lapis_battery_temp_c100): from 40 C to LUT 6, from 44 C to LUT 10 (1600 MHz), back a degree lower (lapisbig_heat=0: none). It measures what cpu4 and cpu0 really run at (bound to each, a one-cycle loop timed) at the start and after each step: "LAPIS CPUFREQ: big: LUT ...; measured cpu4 ... MHz, cpu0 ... MHz".

## 2026-12-01: Android baseline for the remaining drivers

Run `tools/lapis_android_hw_baseline.sh [adb-serial]` on the host while Lapis
is booted into Android and ADB Shell has root. One capture records bindings,
USB device-tree resources, sensor definitions and the relevant Android HAL
service names. The script reads metadata and does not change hardware state.
[Capture on the test phone](captures/lapis_android_hw_baseline_2026-12-01.txt).

| Subsystem | Observed on Android | First iOS verification target |
|---|---|---|
| USB | `mtu3` at `0x11201000`, xHCI child at `0x11200000`, XS-PHY at `0x11f40000`; device role configured at High-Speed | Resolve the clock, power-domain and PHY references, then enumerate a diagnostic device over the existing cable. Validate host mode separately. |
| Wi-Fi | `wlan` bound at `0x18400000`, `wlan0` and `phy0`; ConnFEM and ConnSCP bound | Observe the Android firmware and power sequence, then verify firmware readiness and a scan before system integration. |
| Bluetooth | `bt@18800000` and Android's Bluetooth HCI service | Identify the active host-to-controller transport and verify HCI command completion. The inventory alone does not establish that transport. |
| GNSS | GPS driver at `0x18c00000`, `mt6685-gps` and Android's GNSS service | Identify the firmware transport and validate location output before Core Location integration. |
| Modem | CCCI/CCIF bindings and CCMNI interfaces; Android Radio HAL | Establish modem readiness and identify the control and data interfaces before starting iOS telephony integration. |
| Camera | MT6878 ISP, SENINF CSI ports, camera I²C devices and CCD RPMsg endpoints | Map one sensor to its CSI port and verify a single frame before adding the remaining cameras. |
| Sensors | Android reports BMI260 acceleration and gyro, QMC6308 magnetometer and SIP1328 light. The visible IIO devices are ADCs. | Identify the sensor transport behind the Android HAL, then verify one timestamped accelerometer stream. The captured SCP endpoint is a candidate to investigate. |

The live USB clock and power cells match `device/runtime_fdt.dtb`.
`sys_ck` and `host_ck` reference TOPCKGEN at `0x10000000` (clock
indices `0x1f` and `0x20`). `frmcnt_ck` references PERICFG_AO at
`0x11036000` (index `0x12`). The SPM power-domain argument is `5`.
The MTU3 node references `usb2-phy0@11f40000`, which uses a fixed 26 MHz
reference and has USB2 calibration properties in the device tree. Resolve
these dependencies before probing the MTU3 register windows after LK.

The capture is an Android reference. Each subsystem still needs an iOS
driver and its own hardware verification.

### USB preflight at LK handoff

`tools/lapis_shim/tusb.c` prints the SSUSB power and SRAM acknowledgements,
PERISYS bus protection, the USB system and host clock selectors and gates,
and the frame-counter clock gate. It only reads the always-on control
blocks. The first phone run establishes which prerequisites LK leaves
active before an MTU3 MAC or PHY access is attempted.

Build it as the Volume Down option alongside the existing k61 payload:

```sh
LAPIS_NO_GPUFW=1 tools/lapis_dual_image.sh /path/to/k61/payload.bin /path/to/usb-preflight.img tusb
```

Choose **Vol− = test** at the dual-boot prompt. Take a picture if needed,
then press Power at the prompt to chain directly into Android so the
console survives. On Android, extract the lines beginning with
`LAPIS USB` from `/sys/fs/pstore/console-ramoops-0`. QEMU verified the
probe entry and pstore output using the hardware-free branch.

On the phone, the preflight completed and Android kept its console in
pstore. At LK handoff the SSUSB power acknowledgements were both set,
PERISYS protection was clear, SRAM power-down acknowledgement was clear,
and the system, host and frame-counter gates all reported enabled. The
system and host selector values were both 1. These are handoff readings.
The next probe can try reading MTU3 status while these conditions hold.
[Phone log](captures/lapis_usb_preflight_2026-12-01.txt).

The controller probe read IPPC hardware ID `0x20180724` and sub-ID
`0x10080000`. The device domain and USB2 port were disabled at handoff.
Temporarily enabling the two controls left both clock readiness registers at
zero after 50 ms. The probe restored the original IPPC settings and Android
booted. Android's regulator class reported the `mt6369_vusb` rail enabled
at 3.0 V while Android owned the port; the rail was not measured at handoff.
[IPPC capture](captures/lapis_usb_status_2026-12-01.txt) and
[temporary power test](captures/lapis_usb_power_2026-12-01.txt).

The next probe retains the k61 HakiOS payload and logs the reset controls,
reference clock control and UNIVPLL registers. It reads the device and port
controls back immediately after each temporary enable sequence. It skips
the sequence if reset is held and checks restoration before chaining to
Android. This separates a rejected control write from a clock timeout
without adding PHY or regulator writes.

The HakiOS reference at `62e09f8` puts its polled USB command channel in
the loader, on top of the EFI USB device protocol. Lapis needs its own MTU3
and PHY backend for that interface because the LK shim does not supply the
EFI protocol. First verify controller readiness and endpoint-zero
enumeration. USB services inside iOS are a separate milestone.

After the OTA to HyperOS `OS4.0.11.0.XPPMIXM`, Slot A was active and the
16 GiB `iosroot` still had its APFS container header. The k61 probe was
repacked from the updated Android boot image. At LK handoff,
`IP_RESET=0x10411021`: the global software reset was asserted and the
separate device reset bit was clear. The probe skipped enabling the port.
Android returned on Slot A and the original boot image was restored and
verified. The next hardware experiment is a temporary release of the
global reset with the host and device paths initially disabled.
[Slot A phone log](captures/lapis_usb_clock_2026-12-02.txt).

The temporary reset release worked on Slot A. Clearing bit 0 changed
`IP_RESET` from `0x10411021` to `0x10411020`. With the host still powered
down, the device and USB2 port enable bits latched. Status became
`IP_PW_STS1=0x01003d0f` and `IP_PW_STS2=0x1`, meeting the readiness
conditions, and the device MAC reported eight TX and eight RX endpoints.
The test restored the original control registers before chaining to Android.
This verifies register access and clock readiness. Host enumeration over
endpoint zero is the next test. [Reset-release log](captures/lapis_usb_reset_2026-12-02.txt).

The EP0 probe opens a bounded 12-second USB2 device session after the same
verified reset release. It polls for a bus reset and USB SETUP packets,
serves small device and configuration descriptors, and logs whether the
host completed configuration. If natural VBUS detection produces no bus
activity within four seconds, it tries the MAC's force-VBUS quirk from
the board DT. It disconnects and restores the original IPPC state before
returning to Android. This is a shim test of USB enumeration for the HakiOS
loader path. The private test VID/PID `1209:0001` is shared and must not
be used on a distributed device.

The first EP0 phone test saw two bus resets and three eight-byte SETUP
packets with natural VBUS detection. Linux detected a new high-speed USB
device on the same port, then timed out on the 64-byte device-descriptor
read (`-110`). It never registered the test VID/PID. The controller
restored the IPPC controls and Android enumerated normally afterward.
The next probe needs a bounded trace of setup words and EP0 TX/status
transitions to distinguish a missing IN packet from an uncompleted status
stage. [EP0 phone log](captures/lapis_usb_ep0_2026-12-02.txt).

The transaction trace showed three `GET_DESCRIPTOR(Device)` requests for
64 bytes and an 18-byte response queued each time. TX_READY already read
clear while the FIFO still indicated data. The following probe enabled
the EP0 event latch and waited for the completion event and FIFO drain
before finishing the data stage.

The event-based probe completed USB2 enumeration on Lapis. The host
registered `1209:0001` as high-speed; the phone saw two bus resets, six
SETUP packets and a completed `SET_CONFIGURATION`. Natural VBUS detection
was sufficient. The probe then disconnected, restored the IPPC state and
chained into Android. The original Slot A boot image was restored and
verified. [Initial transaction trace](captures/lapis_usb_ep0_trace_2026-12-02.txt)
and [successful phone and host log](captures/lapis_usb_ep0_event_2026-12-02.txt).

Next, add one bulk IN/OUT pair for an in-memory request/reply test. Use
that to validate the transfer and completion semantics required by the
HakiOS loader's USB transport before wiring its command channel.

The bulk probe advertises endpoint 1 OUT and 1 IN at USB2 High-Speed.
After configuration, it submits one 512-byte-capacity RX buffer through
MTU3 QMU and echoes exactly the received bytes through TX. Its DMA
descriptors and buffer are in shim-owned, cache-disabled memory, and the
probe stops both queues before handing off to Android. The host helper
`tools/lapis_usb_echo.py --port 1-4` uses Linux usbfs and compares both
length and contents. The host needs write access to the private test
device (`1209:0001`). QEMU verified the probe entry and pstore path with
the hardware-free branch.

The first cable test enumerated at High-Speed and completed both QMU
transfers. The phone recorded 18 bytes received and the echo TX done
event. Both queue error registers stayed zero and the queues were inactive
before restoring IPPC. Android enumerated afterward on the same port.
[Phone and host kernel log](captures/lapis_usb_bulk_2026-12-02.txt).

The host helper reported `ENODEV` on that run, so host-side payload
verification did not complete. The follow-up holds the device connected
for one second after TX completion to let usbfs return the IN transfer,
and the host helper identifies which operation fails if an error recurs.

With the disconnect delayed, the host helper received all 18 bytes and
verified an exact match, including embedded non-text bytes. The phone
again recorded both QMU completion bits, zero queue errors, and inactive
queues before restoring IPPC. Android returned and the original Slot A
boot image was restored and verified.
[Verified bulk echo](captures/lapis_usb_bulk_drain_2026-12-02.txt).

Building `tusb` with `SHIM_DEFS=-DLAPIS_USB_GETVAR` advertises the
fastboot interface class/subclass/protocol (`ff/42/03`) and processes one
read-only request in the shim. `getvar:product` returns `OKAYlapis`;
other commands get `FAILunsupported command`. The default build still
runs the echo test. This tests the HakiOS-style command exchange without
implementing kernel staging or a fastboot command server inside iOS.

On 2026-12-02 the exchange completed on the phone: the host verified
`getvar:product` -> `OKAYlapis`, and the shim logged `getvar product
accepted`, RX 14 bytes, TX 9, both QMU error registers zero and the queues
inactive before restoring IPPC. Android returned and the original Slot A
boot image was restored and verified. The first two runs sent the old
18-byte bulk echo payload because the helper had no getvar mode, so the
shim answered `FAILunsupported command`; the next reached the probe but
the helper could not open `/dev/bus/usb` (the private `1209:0001`
interface has no udev uaccess rule). `tools/lapis_usb_echo.py` now uses
the interface's sibling sysfs path and `--getvar-product`, and runs as
root for the test. [Verified getvar log](captures/lapis_usb_getvar_2026-12-02.txt).
The HakiOS loader's command channel is now wired onto the same MTU3
transport: building `tusb` with `SHIM_DEFS=-DLAPIS_USB_LOADER` serves a
small fastboot-protocol subset instead of the one-shot echo. `getvar`
answers `product=lapis`, `version=0.5`, `max-download-size=0x4000000`
and `serialno=LAPIS0001`; `download:<hex>` stages a `SWEETXNU` payload in
the free bank at `0x90000000` (64 KiB QMU chunks, 64 MiB limit);
`oem run` validates it with `loader_check_at` and only then replies
`OKAY` and calls the same `loader_boot_at` path as the appended payload;
`reboot` restarts to Android. `flash:` and `erase:` are refused, so the
loader cannot write storage. Before jumping, the shim stops both QMU
queues and restores `USB2_POWER`, `USB_MISC`, `USB2_PORT`,
`DEVICE_POWER` and `IP_RESET` to the LK handoff values.

Each transfer uses a two-GPD one-shot ring. After a completion the
hardware points at the software-owned sentinel, and `QMU_START` is
ignored while the queue is active, so `bulk_queue` stops the queue, waits
for `QMU_ACTIVE` to clear, rewrites the start address, re-enables the
endpoint DMA request (`DMAREQEN`, bit 29) and starts it again. This is
the point the first hardware run has to prove: the host preflight sends
two short `getvar` commands before the 28.5 MB download, so a bad restart
fails early, before any payload is staged.

The command channel was proved on the phone on 2026-12-02. v4
(`d7398634…`) staged the payload, but the kernel's `ufshc_probe` refused
the controller because the USB path skipped the UFS bring-up that
`shim.c` runs, and storage fell back to the stale loader page until it
timed out. v5 adds the same `ufs_bring_up`/`ufs_set_hs`/`ufs_park_tur`
sequence; with v5 (`0ef01cf5…`) the two-command preflight, seven GPD
chunks of 28,491,456 bytes, `oem run`, native UFS (`lapis ufs:
/dev/ufs_iosroot is read by this kernel's own driver from LUN 2`) and
the iOS lock screen all came up. The stock `boot_a` was restored and
verified afterwards (`93887bd1…`).

A second v5 run with the updated Linux host helper staged all 28,491,456
bytes of k61 and received `OKAY` for `oem run`. The phone log confirmed
native UFS, SpringBoard startup and both volume-key events. The user
confirmed the home screen, touch and volume controls worked. Android
returned and the original Slot A boot image was restored and hash-verified
(`93887bd1…`).

The test image is
`artifacts/.xnu27-usb-loader/usb-loader-v5.img`, sha256
`0ef01cf51c4ffa7d751d8c59e383d6d16084e4edef7db9c45531af08dca0c6df`
(64 MiB; k61 payload `37cb34ac…`, Android fallback at `0x1c00000`).
Flash it to `boot_a`, hold Volume Down at the dual-boot line, then run
`tools/lapis_usb_echo.py --port 1-4 --stage <payload> --run` as root.
If the loader fails it prints the reason and returns to the dual probe's
"press Power = Android" prompt; restore the stock Slot A image with
`artifacts/.xnu27-usb-loader/write-boot-a.sh restore`.

## 2026-12-02: Wi-Fi firmware baseline

The `Wi-Fi firmware bring-up` section of
`tools/lapis_android_hw_baseline.sh` captures the live Android device-tree
resources, driver dependencies, partition names and selected startup
messages. Verified on HyperOS `OS4.0.11.0.XPPMIXM`.

- The WLAN node at `0x18400000` describes a register window at
  `0x18000000` of length `0x700000`. Its `memory-region` resolves to a
  20 MiB reserved DMA pool at `0x86b00000` in the running Android tree.
- `wlan_drv_gen4m_6878` depends on `conninfra` and `connfem`. Android
  exposes `connsys_wifi_a` and `connsys_wifi_b`.
- The observed startup took about 188 ms from WMMCU power-on start to
  completion, then about 201 ms to the WLAN Ready bit. The driver logged
  hardware ID `0x31`, successful loads of `wifi.cfg` and
  `txpowerctrl.cfg`, and that it read patch information without
  downloading the MCU patch in this run.

Resolve who loads the MCU image and which clock and power acknowledgments
are present at LK handoff before selecting firmware or adding register
access to the iOS driver. Compare that state with Android's Ready
milestone, then use a firmware command with a verified reply as the first
driver test.

Both `connsys_wifi` slots carry an image header named
`connsys_wifi_mt6878_mt6631`. The saved LK binary contains the same image
name, the `consys_emi_reserved` label and `conninfra_smc_set_emi_addr`.
The runtime tree places the shared CONNSYS firmware reservation at
`0x85e00000`, separate from the WLAN DMA pool. These identify LK as a
candidate for preparing firmware, pending a live handoff measurement.

The `twifi` shim probe reads SPM power/reset/isolation and INFRACFG_AO
bus-protection status. It leaves CONNSYS registers and the Wi-Fi power
state untouched. The dual image retains k61 on Volume Up and stock
Android by default. QEMU verified the diagnostic banner, pstore capture
and the return-to-Android prompt. The actual MT6878 register reads require
the phone.

[Handoff capture on the phone](captures/lapis_wifi_preflight_2026-12-02.txt).
Both CONNSYS power acknowledgments were set (`CONN_PWR_CON=0xc200000d`).
The AP reset was released, isolation and the bus-clock disable were clear,
and AP-to-CONNSYS RX/TX protection was clear. CONNSYS-to-AP RX/TX protection
was still set. The probe therefore establishes access prerequisites on the
AP side, while WLAN MCU readiness and firmware contents remain to be
measured. Android returned through the probe's Power prompt, and the stock
`boot_a` was restored and hash-verified.

The WFSYS follow-up reads four registers in the CONNSYS always-on region:
top power request, WM CPU reset, WFSYS sleep protection and off-domain
reset status. It skips those reads unless the AP-side prerequisites from
the first probe are met. It does not access WLAN DMA or start the WM CPU.
QEMU verifies the pstore and Android return prompt with hardware access
compiled out. The phone run is needed to read the actual WFSYS values.

[WFSYS handoff capture](captures/lapis_wifi_wfsys_2026-12-02.txt).
The phone reached all four status reads. WFSYS top power was not requested
(`WF_TOP_PWR=0x52`), the WLAN MCU and off-domain bus reset were asserted,
and both WLAN sleep-protection bits were set (`WF_SLP_STA=0xff000000`).
CONNSYS remained powered, so the next test can focus on the WFSYS power
sequence and leave the MCU in reset until the firmware mapping is confirmed.
Android returned and the stock `boot_a` was restored and hash-verified.

Build `dual twifi` with `SHIM_DEFS=-DLAPIS_WIFI_POWER_PROBE` for the
temporary WFSYS power test. It checks the cold-state prerequisites,
requests power with the WM CPU held in reset, then polls for bus reset
release and removal of sleep protection. It reads the WFSYS IP version
only if the WFSYS and DMA protection checks pass. The probe restores the
saved sleep control and power request. If restoration cannot be verified,
Power requests a full reboot instead of starting Android in the same boot.
The probe does not start firmware or enable radio traffic.

[First power-probe capture](captures/lapis_wifi_power_precheck_2026-12-02.txt).
LK left the software sleep-protection control at zero while hardware
reported WFSYS and DMA sleep protection asserted. The initial guard
skipped the power request, and stock `boot_a` was restored and verified.
The revised probe uses the hardware protection status as the cold-state
guard. On shutdown it asserts the software request through power-off,
restores the saved control value, then verifies protection again.

[Verified WFSYS power cycle](captures/lapis_wifi_power_v2_2026-12-02.txt).
With the WM CPU held in reset, WFSYS released the off-domain bus reset,
cleared the WFSYS and DMA protection checks, and reported IP version
`0x02040300`. The probe shut WFSYS down and verified the original control
and protection state (`POWER_OFF_STATES=0x0209f600`,
`OFF_SLP_STA=0xff000000`). Android returned and the stock `boot_a` hash
was verified. The next test needs to establish that the WLAN firmware is
mapped in EMI before releasing the WM CPU and waiting for its Ready bit.

The active Slot A LK binary reads the BT, GNSS and WLAN reserved sizes
and places the WLAN image after the first two in CONNSYS EMI. In the
captured tree that gives `0x85e00000 + 0x2e0000 + 0x0a0000 =
0x86180000`. The active `connsys_wifi_a` image has a 512-byte header
followed by 0x1741f8 bytes of firmware, CRC32 `0x18685c43`.

The combined Volume Down probe adds
`-DLAPIS_WIFI_ROM_CRC=0x18685c43u -DLAPIS_WIFI_ROM_SIZE=0x1741f8u`
to the proven power probe. It checks the actual EMI bytes after the
power and bus checks pass. With a matching image, it briefly releases
the WM CPU and polls the WLAN monitor for `0x1d1e`, the vendor driver's
ROM idle marker. It reasserts WM reset and restores the monitor, wake,
and power controls before Android. ROM idle precedes host-driver
initialization, firmware command exchange and scanning.

[Combined WLAN ROM probe capture](captures/lapis_wifi_rom_2026-12-02.txt).
The live EMI CRC matched `0x18685c43`, verifying the LK firmware placement
at `0x86180000`. After the WM reset release the mailbox monitor remained
at zero through the one-second poll. The probe reasserted reset and
verified the original WFSYS state. Android returned and stock `boot_a`
was hash-verified. Before attempting the iOS driver, diagnose WM reset
readback, ROM progress and CONNSYS-to-AP protection during startup.

The follow-up records WM reset readback, the ROM code index, the WM PC
debug register, the mailbox monitor and both CONNSYS-to-AP protection
bits before release, early in the poll and at its end. It checks the
monitor configuration before releasing the MCU and retains the same
firmware CRC gate and verified shutdown sequence.

[WM reset and ROM trace](captures/lapis_wifi_rom_trace_2026-12-02.txt).
WM reset release latched, and both CONNSYS-to-AP protection bits cleared
after release. The WM PC debug register changed from zero to `0x00800058`
and held that value in the early and final samples. The ROM index and
mailbox monitor remained zero. The next comparison is between the
vendor driver's pre-release register setup and the shim's, with
particular attention to the connectivity clocks and EMI mapping.
The probe verified WFSYS shutdown and stock `boot_a` was restored.

The next ROM probe follows the vendor driver's pre-power CONNSYS wake and
PTA coexistence-clock setup. It logs and verifies both clock groups, then
reads the MCU EMI and WLAN peripheral remaps before releasing WM reset.
The MCU EMI field must match the LK CONNSYS reservation (`0x85e0` in
64 KiB units). The probe leaves the remap registers as it found them and
clears only clock bits it added after WFSYS powers down.

[CONNSYS clocks and remap capture](captures/lapis_wifi_rom_clocks_2026-12-02.txt).
Both coexistence clock groups latched, WFSYS passed its power checks,
and the EMI firmware CRC still matched. The MCU-side EMI remap read
`0x00000000` rather than the expected `0x000085e0`, so the guard skipped
WM reset release. Both WFSYS and CONNSYS clock state were restored, and
stock `boot_a` was hash-verified. The MT6878 Android driver delegates EMI
remap setup to ATF. Validate that initialization path and its readback
before retesting the ROM.

The experimental `LAPIS_WIFI_ATF_REMAP` build used the same CONNSYS SiP call as the
installed `conninfra.ko`: service `0xc2000534`, operation `70`, remaining
arguments zero. It calls only after the verified firmware CRC and a
missing MCU remap. WM release requires a successful call and matching
register readback. After the call, the probe restores WFSYS and the
coexistence clocks, then requests a full reboot on Power because the
secure service owns the remap state. Take a photo of the final probe
screen if needed to retain the result across the reboot.

[ATF remap capture](captures/lapis_wifi_atf_remap_2026-12-02.txt).
The vendor SiP call returned zero, while the MCU EMI remap, lock and mode
all still read zero. The WM release guard stopped the ROM test. The probe
restored WFSYS and the clocks and returned through a full reboot. Android
retained the pstore capture and stock `boot_a` was restored and verified.
Compare this readback with the working Android driver before assuming
the register is writable or that zero means the effective map is absent.

[Live Android WLAN register capture](captures/lapis_wifi_android_remap_2026-12-02.txt).
With `wlan0` up, the installed Android driver's CONNSYS diagnostics also
read zero for MCU EMI remap, lock and mode. The WLAN peripheral remap,
however, read `0x1000` in Android and `0x1100` at LK handoff. This matches
the WLAN field described in MediaTek's `mt6878_pos_gen.c`.

The updated ROM probe reports the EMI registers and uses the verified CRC
to check firmware presence. It temporarily sets the peripheral remap
field to `0x1000`, verifies it before WM release, then verifies restoration
after WM reset. The earlier ATF experiment is superseded by the live
comparison.

[WLAN peripheral remap capture](captures/lapis_wifi_peri_remap_2026-12-02.txt).
The Android value `0x1000` latched before WM reset release. The WM PC
still read `0x00800058` in both samples, and the ROM index and mailbox
stayed zero. The probe verified that the peripheral field, WFSYS power,
and CONNSYS clocks were restored. Android returned and stock `boot_a`
was hash-verified. Compare the prerequisite D-die, RF SPI and AFE/PLL
initialization documented in the vendor power-on path before testing
another remap change.

[Android CONNSYS platform baseline](captures/lapis_wifi_android_platform_2026-12-02.txt).
With `wlan0` up, the MT6878 driver reported the MT6631 A-die,
the RF SPI WLAN clock and wake configuration, and the 26 MHz AFE/PLL
settings. The values agree with the fields initialized in
`mt6878_pos_gen.c`. The shim now reads the same fields after forcing
CONNSYS awake and before WFSYS power-on. It also captures SYSRAM and
external-memory power/sleep controls. These additions only read
registers, so board-specific RF calibration remains under the vendor
driver's control.

[CONNSYS platform state at LK handoff](captures/lapis_wifi_lk_platform_2026-12-02.txt).
Before WFSYS power-on, LK had SYSRAM and external-memory power-down controls
set to 3 and 1, versus zero in running Android. The corresponding sleep
controls were zero versus 3 and 1. The RF SPI WLAN clock/wake addresses
and several AFE control fields also differed, while the PLL stability
timer matched. The LK SYSRAM A-die and radio-state words did not match
the initialized Android values. These samples identify missing
platform setup candidates; they do not establish which one stalls WM.
The WM PC and timeout repeated, then the probe verified restoration
and stock `boot_a` was hash-verified.

The `LAPIS_WIFI_MEMORY_PROBE` variant tests the four D-die memory control
fields before WFSYS power-on. It clears SYSRAM and external memory
hardware power-down and sets their hardware sleep controls to 3 and 1,
respectively, as the Android driver does. It logs each readback before
WM release, then restores the original fields after WFSYS shuts down.
The probe leaves SYSRAM contents and the RF and AFE configuration untouched.

[D-die memory control capture](captures/lapis_wifi_memory_2026-12-02.txt).
All four requested fields latched before WFSYS power-on. The WM PC
remained at `0x00800058`; the ROM index and monitor remained zero.
The original memory controls, WFSYS power and CONNSYS clocks were
verified after shutdown. Android returned and stock `boot_a` was
hash-verified. Test the vendor WLAN RF SPI clock/wake and AFE digital
setup next, with board-specific calibration values left alone.

The combined `LAPIS_WIFI_MEMORY_PROBE` and
`LAPIS_WIFI_RF_CLOCK_PROBE` build adds the vendor WLAN clock/wake
address fields and three AFE digital fields to the memory test.
It checks each written field before powering WFSYS and verifies the
saved values after shutdown. The PLL stability timer already matched
Android, and the probe does not run RF calibration or change A-die
registers.

[Combined WLAN clock and AFE capture](captures/lapis_wifi_rf_clock_2026-12-02.txt).
All nine memory, WLAN clock/wake and AFE fields latched. WM still
reported PC `0x00800058` with ROM index and mailbox zero. The probe
verified restoration of all nine fields, WFSYS power and CONNSYS
clocks. Android returned and stock `boot_a` was hash-verified.
Compare the live Android WM boot-status and shared SYSRAM initialization
path before trying additional clock fields.

[Android WM comparison](captures/lapis_wifi_android_wm_2026-12-02.txt).
Running Android reported a ROM index of `0x1d1e` and a WM PC in the
`0x0090xxxx` range. The vendor SYSRAM initialization routine also
selects hardware clock requests and sets the CONNSYS-side EMI window
to `0x04000000–0x43ffffff`, confirmed by live Android readback.

The `LAPIS_WIFI_EMI_PATH_PROBE` build adds those three settings to the
verified memory and RF-clock sequence. It captures the prior values and
verifies restoration after shutdown. It leaves shared SYSRAM contents
and the separate MCU EMI remap register untouched.

[CONNSYS EMI path capture](captures/lapis_wifi_emi_path_2026-12-02.txt).
At LK handoff the clock mode was 2 and the EMI range was
`0x00000000–0x7fffffff`. The Android clock mode and range both latched.
The WM PC remained `0x00800058`, and the ROM index and mailbox stayed zero.
All controls and stock `boot_a` were restored and verified. The next
comparison should focus on the vendor's shared SYSRAM initialization
and the controller boot state before repeating any EMI or clock changes.

The `LAPIS_WIFI_SYSRAM_PROBE` variant initializes five shared SYSRAM
words before WFSYS power-on. It copies the D-die word from the live
read-only hardware register, as confirmed on Android, uses the A-die ID
measured on this phone, and sets production build mode, 26 MHz clock
type and the WLAN status bit. Each word is read back before WM release
and restored after shutdown. The diagnostic reports only whether the
D-die copy and restore verified. It leaves the rest of SYSRAM and
board-specific RF calibration untouched. Either the ROM index or the
mailbox idle marker can now establish ROM completion.

[Shared SYSRAM test capture](captures/lapis_wifi_sysram_2026-12-02.txt).
All five words verified before WM release. WM still showed PC
`0x00800058`, ROM index zero and mailbox zero. The probe verified
restoration of the SYSRAM words and prior platform fields, then Android
returned and stock `boot_a` was hash-verified. Further testing should
compare the vendor's actual cold WM startup sequence, including the
operations immediately before reset release, with the shim trace.

[Android WLAN startup trace](captures/lapis_wifi_android_startup_2026-12-02.txt).
Run `tools/lapis_android_wifi_trace.sh SERIAL` over USB to capture a
single Android Wi-Fi off/on cycle in a private tracefs instance. The
observed cycle restarted WM and reached Ready. CONNSYS may stay running
for other radios during this comparison, so it is a WM startup trace
rather than a full cold boot of the shared subsystem.

Android requested WFSYS power with `0x57460092`. The shim used the LK
baseline `0x52` and set the request bit, yielding `0x574600d2`.
In `conn_rgu_on.h`, the differing bit 6 masks the two power-acknowledgment
checks before power-on. Android then programmed the MCU bus timeout and
debug window before releasing WM reset. About 189 ms later Android
logged ROM power-on completion, followed by WLAN Ready. This trace
identifies the startup operations to compare in the next phone probe.

The `LAPIS_WIFI_VENDOR_STARTUP_PROBE` build clears the power-ACK mask in
the WFSYS request, then configures the WM bus timeout and the debug window
before the mailbox monitor and WM reset release. It checks the fields
before starting WM and restores the timeout, debug controls, remap and
power-ACK mask before returning to Android. The optional Android
driver-own interrupt diagnostics are outside this probe.

[Vendor startup sequence test](captures/lapis_wifi_vendor_startup_2026-12-02.txt).
The request read back as `0x92`. The WM bus timeout and debug window
controls all latched. WM still reported PC `0x00800058`, ROM index zero
and mailbox zero. The test verified restoration of the debug window,
WFSYS and CONNSYS controls. Android returned and stock `boot_a` was
hash-verified. The next diagnostic can collect the vendor WM debug
result registers while the MCU is stalled, before reasserting reset.

The stall-capture build reads the vendor AHB/APB timeout latch and
CONNSYS-to-AP timeout words before WM release and again after a ROM
timeout. On timeout it also reads the WM link-register debug output
and debug-window results 2–18 with the existing window still mapped.
The startup writes and restoration sequence are unchanged by the
additional readback.

[WM stall capture](captures/lapis_wifi_stall_2026-12-02.txt).
The early and final samples both showed WM PC `0x00801cac`, beyond the
earlier `0x00800058` sample. The AHB/APB latch did not change. The
CONN2AP timeout words changed from zero to `0x00e0a631` and
`0xffffffd8`. The vendor register layout decodes this as a write with
transaction ID 49. The address alone does not identify the instruction
or the cause. The probe restored the controls and stock `boot_a` was
restored and hash-verified before the USB cable was disconnected.

The mobile WM core probe additionally records the timeout write data
and the vendor WM debug selector values before resetting WM. Its Termux
bundle reconstructs the diagnostic boot image from the verified stock
Slot A partition and saves that original image on the phone. The probe
menu offers Android and the Volume Down test. The bundle collects the
ramoops log and restores the original image after the test.

[Mobile WM core capture](captures/lapis_wifi_mobile_core_2026-12-02.txt).
The Termux build reached the WM reset-release test and repeated the
ROM timeout at PC `0x00800058`. CONN2AP started clear and latched
`0x00a0a601`, a 32-bit read (transaction ID 1) at `0xfffffffc`.
The preceding probe had latched a write near the same address boundary
at `0xffffffd8`. The mobile debug window and selector output repeat
`0xfffffffc`; they do not identify the originating instruction or
prove a stack-pointer fault. The log verifies controller restoration
and shows the Android return prompt. It does not contain the Termux
`boot_a` restore result. Compare the CONN2AP capture during a successful
Android WM startup to distinguish a normal transient from a failing
access before changing the startup sequence again.

The user confirmed Termux reported `Original boot_a restored and verified`.
The Android comparison script, `tools/lapis_android_wifi_bus.sh`, runs as
root in Termux on the same HyperOS release. It samples the three CONN2AP
timeout words before, during and after one Wi-Fi restart and saves only
those reads and the WM startup milestones. Android rejected the Wi-Fi
service command in the Termux root session, so the user toggles Wi-Fi
from Quick Settings. After Enter, the script samples for up to 20
seconds. It uses a fresh WM Ready message to verify startup.
The test does not require association with an access point. Failed
register reads during the transition remain in the log.

[Manual Android bus capture](captures/lapis_wifi_android_bus_2026-12-02.txt).
The capture ended with `wlan0 up`. No fresh WM startup or Ready markers
were present, so this is an Android comparison sample without a proven
controller restart. Of 94 timeout address reads, 35 returned
`0xdeadfeed`. The remaining 59 contained neither `0xfffffffc` nor
`0xffffffd8`, nor any address in `0xffff0000–0xffffffff`. Metadata
`0x00a0a601` occurred twice. One adjacent address read was `0xf03a8a5c`;
the other returned `0xdeadfeed`. Reads of separate words are sequential
and may observe different transactions. A startup-aligned comparison
requires an independent WM release or Ready marker.

The Termux startup trace (`tools/lapis_android_wifi_bus_trace.sh`)
uses a private tracefs instance and a common clock for WM reset release,
the firmware-ready check and its return status, and the three CONN2AP
diagnostic readbacks. The readback probe is gated on the SHA-256 of the
measured `conninfra.ko` because it uses a verified instruction offset.
The script verifies a WM reset release, a successful Ready check and a
non-sentinel address read in between. It saves the trace even if that
sequence is missing and removes its probes on exit.

On the phone, the Termux session verified the module hash but tracefs
rejected a setup write with `Operation not permitted`. The read-only
vendor diagnostic fallback samples WM reset (`0x18000120`) and WFSYS
power (`0x18060a10`) alongside CONN2AP. It labels off and on phases
after the manual toggle and requires consistent reset/power readback
to report the WM transition. A `0xdeadfeed` power read does not qualify.

[Android WM and bus power-transition capture](captures/lapis_wifi_android_wm_bus_2026-12-02.txt).
WFSYS power-state readback changed from `0x3df40800` after Wi-Fi off to
`0xfdf5f6f0` after Wi-Fi on, with the off-domain bus reset-release bit
changing from zero to one. WM reset reads were `0xdeadfeed` while off and
`1` after the toggle. The capture ends with `wlan0 up` but has no fresh
firmware Ready marker or valid asserted WM reset readback.

The first nonzero, non-sentinel timeout address during the on phase was
`0xf03a8a5c`. None of the 45 non-sentinel address reads hit the
`0xffff0000–0xffffffff` range seen in the shim. On Android the active
power-state value differs from the shim's `0xfd09f6f0` by
`0x00fc0000` (bits 18–23). The available register header leaves that
status word unnamed at field level, so the difference is a diagnostic
lead rather than a control value to write.

That last difference compares different stages: the shim
`POWER_ON_STATES` value was logged before WM reset release, while
Android's `0xfdf5f6f0` sample was after release. The MediaTek source
only names bit 30 at this address. The mobile power-comparison image
keeps the same WM startup writes and samples the raw state, the RGU
debug word and the clock-generator debug word before reset release,
early after release, around 200 ms and at the result. The Termux bundle
captures the same Android register group before flashing and combines
both captures when restoring stock `boot_a`.

[Mobile power comparison](captures/lapis_wifi_power_comparison_2026-12-02.txt).
The six-bit power-state difference persisted after WM reset release:
the shim still read `0xfd09f6f0` in every ROM phase, while Android read
`0xfdf5f6f0` when WM reset read back as released and the clock debug
word was `2`. The corresponding RGU debug words were `0x3dd8777f`
on the shim and `0x3ff8777f` in one Android sample, differing in bits
21 and 25. The clock debug word matched in those samples. The Android
register reads are sequential and the same capture includes idle
samples, so these comparisons do not establish causal bit meanings.
The ROM timed out at `0x00800058` and CONN2AP recorded a read at
`0xfffffff8`, another address near the prior failure boundary.
The captured shim log verifies controller restoration; it does not
include the Termux flash-restore confirmation.

The user confirmed original `boot_a` was restored after the mobile
power comparison. MediaTek provides separate named RGU registers for
WFSYS and CONN_INFRA_OFF power acknowledgment and for SYSRAM and
external-memory isolation. The vendor D-die sequence also clears the
acknowledgment mask on CONN_INFRA_OFF_TOP_PWR_CTL, a different control
from the WFSYS acknowledgment mask already tested. Compare those
named status and control fields before attributing the aggregate
debug-word difference to a specific domain or making another write.

The next mobile variant reads the named RGU power, acknowledgment and
memory-isolation registers in Android and through the shim's ROM stages.
It tests the vendor CONN_INFRA_OFF acknowledgment-mask setting only if
the mask is set and the shared domain reports both acknowledgments
while forced awake. It verifies the temporary field change and restores
that bit after WFSYS shuts down. The sample does not change the RGU or
power debug output words themselves.

[Mobile RGU comparison](captures/lapis_wifi_rgu_comparison_2026-12-02.txt).
The CONN_INFRA_OFF control changed from `0x72` to `0x32` and was
restored to `0x72`. Valid Android samples and the shim both showed
`0x03000001` for the two named power-acknowledgment registers, and zero
for SYSRAM/external-memory power-down and isolation when the words were
readable. Android's OFF control reads themselves all returned
`0xdeadfeed`, so its actual mask was not independently verified.
The shim power debug word stayed at `0xfd09f6f0`. WM PC reached
`0x00801cec` at 200 ms and returned to `0x00800058` by the final
sample; the ROM index and mailbox stayed zero. CONN2AP again reported
a read timeout at `0xfffffff8`. Earlier traces also showed WM progress
beyond `0x00800058`, so this run does not isolate an effect of the mask.
The shim verified rollback; the Termux flash-restore result is separate.

The user confirmed stock `boot_a` was restored. To establish when the
near-wrap address appears, the mobile `LAPIS_WIFI_WM_TIMELINE_PROBE`
logs WM PC, ROM index, mailbox and the CONN2AP metadata/address from
immediately after reset release through one second. It retains the
first observed metadata change between scheduled samples and prints
only after the recording window. The metadata and address are separate
register reads. The probe keeps the RGU startup settings and rollback
from the preceding test.

[Mobile WM startup timeline](captures/lapis_wifi_wm_timeline_2026-12-02.txt).
At 10 microseconds the sampled PC was `0x0080018c` and the CONN2AP
latch was still clear. The first recorded latch change was at 15
microseconds, with a read at `0xf0380000` and PC `0x008001bc`.
MediaTek's WLAN EMI helper keeps the low 24 address bits. That gives
offset `0x380000`, exactly the Wi-Fi image offset in CONNSYS EMI; the
corresponding AP address is `0x86180000`, where the probe verified
the firmware CRC. This points to checking the WM-side path to the
existing EMI contents.

At 25 microseconds the latch reported a write at `0xffffffe4`;
at 50 microseconds it reported a read at `0xfffffff8`, with PC
`0x00800058`. Later samples alternated near-wrap read addresses.
The timing shows the firmware-base read was observed before the
near-wrap addresses. It does not independently identify the failing
translation or protection step. The user confirmed stock `boot_a`
was restored.

The EMI-route mobile comparison reads the MT6878 CONN2AP link and EMI
sleep status, EMI request control, GALS debug word, and AXI read-address,
read-response and busy latches. Android samples the same registers with
Wi-Fi connected. The shim records them before WM release, following
the first CONN2AP latch change, and at the end of the timeline. These
are sequential reads; the first snapshot describes conditions near the
fault. The added instrumentation performs no control writes and reuses
the preceding test's WFSYS setup and rollback.

[Mobile EMI route comparison](captures/lapis_wifi_emi_route_comparison_2026-12-02.txt).
The firmware CRC still matched. The first CONN2AP latch change was at
16 microseconds, at the same `0xf0380000` address and PC `0x008001bc`
as the previous run. At that point the sampled CONN2AP sleep word
had lost its protection-enable and ready bits and EMI sleep status had
changed from 4 to 0. AXI S1 read-address, response and busy latches were
zero throughout the shim samples. The CONN2AP sleep timeout bit was
already set before WM release and was also present in both readable
Android samples of that register. The Android EMI control, GALS debug,
AXI S1 response and busy values that were readable also matched the
shim's final values. Android supplied sentinel values for every read of
EMI sleep status and the AXI S1 read-address latch, leaving those
comparisons open. Most Android samples were sentinels (44 of 54).
The user confirmed stock `boot_a` was restored.

[Android EMI startup sample](captures/lapis_wifi_android_emi_startup_2026-12-02.txt).
The Wi-Fi toggle produced 56 usable EMI sleep reads (26 zero, 30 with
bit 2 set) and 52 usable AXI S1 read-address latch reads (all zero).
The CONN2AP sleep status also included both `0xb0c88000` and
`0x00008000`, the same two words seen around WM release in the shim.
These fields therefore do not distinguish the stalled shim from this
working Android capture. Android logged `wlan0 up` and WM reset
deasserted, but the sampled reads are sequential and there is no
fresh ROM-ready milestone in this log.

None of the 54 usable Android CONN2AP address-latch reads landed in
`0xffff0000–0xffffffff`; 33 landed inside `0xf0380000–0xf04f41f7`,
the firmware payload's WM address range. This is evidence for the
near-wrap accesses as a failure signature, not evidence about which
instruction caused them. The addresses in this capture are diagnostic
latch values rather than a log of every memory transaction.

The installed `wlan_drv_gen4m_6878.ko` has no firmware-load call in
`soc7_0_McuInit` before reset release. The partition header identifies
its first payload as `connsys_wifi_mt6878_mt6631`, and its calculated
CRC agrees with the shim's live CRC. The next comparison is the stock
CONNINFRA setup and wake sequence before `soc7_0_McuInit`. In the
MT6878 first-power-on sequence, `connsys_low_power_setting_mt6878_gen`
configures the DDR acknowledgment wait and timeout in the off-domain
`CONN_CFG_EMI_CTL_0` at `0x18011100`. The earlier route probe sampled
the separate always-on control at `0x180013a0`. The associated
`CONN_CFG_EMI_CTL_1` at `0x18011104` exposes AP-bus, DDR and clock
acknowledgment and error bits, and `CONN_CFG_EMI_CTL_WF` at
`0x18011114` exposes the WLAN requests. These addresses were absent
from the previous captures. Compare the request and acknowledgment
readbacks in Android and in the existing probe before changing controls.

The mobile `LAPIS_WIFI_EMI_ACK_PROBE` comparison records those three
off-domain registers and the two EMI probe words at `0x18011130` and
`0x18011134`. It samples before WM reset release, at the first
observed CONN2AP latch change, and at the scheduled timeline points.
The reads are sequential. Android samples the same registers during
one manual Wi-Fi restart, with WM reset and CONN2AP address as context.
The installer requires usable Android acknowledgment, WLAN request
and EMI probe readbacks before writing the diagnostic image. It saves
an incomplete baseline separately if those reads could not be obtained.
The added instrumentation is read-only. The existing power sequence
and verified `boot_a` restoration carry over from the preceding probe.

[Android and shim EMI handshake comparison](captures/lapis_wifi_emi_ack_comparison_2026-12-02.txt).
Android returned `0x00148004` in all 56 usable reads of the off-domain
EMI control. The shim had `0x00100004` before WM release and at the
first recorded latch change. The difference, `0x00048000`, is bits 18
and 15. MediaTek sets both during CONNINFRA first-power-on. Bit 18
sets the DDR acknowledgment wait behavior during the sleep-protection
transition. Bit 15 strobes the DDR timeout-counter update. The live
Android readback has the timeout-limit field at zero, so it does not
tell us the value accepted by the counter during initialization.

The acknowledgment word changed from `0x81818181` to `0x85858585` in
the shim. Both values also occur on Android. The four acknowledgment
bits were set by the 13-microsecond shim sample, and the corresponding
error bits were clear in every valid Android and shim observation.
This checks the power/clock handshake, not whether the addressed EMI
read transaction completed. The aggregate EMI-request bit was seen in
active Android `EMI_PROBE` values but was absent in the shim samples.
Android also reported `EMI_CTL_WF=1` six times, while the shim reported
zero. These fields may reflect later activity once Android WM is
running, so neither difference justifies forcing a request.

At 13 microseconds the shim's address was `0xf0380000` with metadata
still read as zero. The first observed metadata change, at 22
microseconds, accompanied address `0xffffffec`. Earlier captures
recorded nonzero firmware-base metadata. The two latch words are
sequential and this run's extra instrumentation adds reads near that
transition. Android again had no near-wrap addresses across 54 usable
reads. The test still timed out waiting for ROM idle. The user
confirmed that the original boot image was restored.

The `LAPIS_WIFI_DDR_SLEEP_PROBE` variant enables only the vendor's
DDR acknowledgment setting for sleep-protection transitions (bit 18
of off-domain `CONN_CFG_EMI_CTL_0`) while CONNINFRA is awake and before
WFSYS power-on. It checks that the setting is still active before
releasing WM, records the same EMI/WM timeline, and verifies restoration
of the saved bit after WFSYS shuts down. Bit 15 and the timeout-limit
field are outside this test. The vendor register description says the
timeout counter is loaded on a rising edge of bit 15. A raw readback
alone cannot establish the previously loaded value for rollback.
This experiment reuses the Android reference from the preceding
capture and requires one diagnostic Android reboot with Volume Down.

[DDR sleep-transition capture](captures/lapis_wifi_ddr_sleep_2026-12-02.txt).
Bit 18 read back set before release and in all 17 scheduled samples.
Bit 15 remained zero. At about 13 microseconds the first latched
transaction read `0xf0380000` at PC `0x008001bc`, with the four
power/clock acknowledgments set and no acknowledgment errors. The
near-wrap accesses returned, and the ROM index and monitor stayed
zero through the one-second window. The final PC `0x00801cac` had
already been observed in the earlier WM stall capture, so this
endpoint does not establish progress from the setting change.
The firmware CRC and restoration of bit 18, WFSYS, and the saved
platform and clock controls all verified. The user confirmed that
the original boot image was restored. This isolates bit 18 as
insufficient to bring up WM on its own; the DDR timeout counter
has not been tested.

The follow-up `LAPIS_WIFI_DDR_TIMEOUT_PROBE` keeps bit 18 as in the
preceding test and adds the installed MediaTek driver's 1023-cycle
DDR timeout update before WFSYS power-on. It requires the observed
zero limit/update baseline, checks the limit before the update, and
gates WM start on update-bit readback. Register readback does not
expose the hidden counter. The probe clears the visible timer fields,
rolls back the WFSYS/platform controls and presents a compact result
before a full reset to Android. Capture that screen first, because
ramoops retention across the reset is unverified. The mobile finish
script restores the stock boot partition even if the probe log was
lost across reset.

[DDR timeout capture](captures/lapis_wifi_ddr_timeout_2026-12-02.txt).
The limit write produced `0x00143ff4`, then the update edge produced
`0x0014bff4`. All 17 scheduled samples read 1023 in the limit field
and saw the update bit set. All had clear power/clock ACK error bits.
The first changed latch again reported a read at `0xf0380000` with
PC `0x008001bc`, this time at 14 microseconds versus 13 microseconds
with bit 18 alone. Both captures sampled near-wrap addresses 16 times
and ended at PC `0x00801cac` with ROM index and mailbox zero. The
configured timeout update did not make WM reach ROM idle. These are
configuration readbacks, so the hidden counter itself remains unobserved.

The shim logged the cleared timer fields, restoration of bit 18 and
the WFSYS/platform/clock checks. It showed the full reboot prompt and
the probe log was recovered from Android. The log does not include
the separate Termux stock-partition verification. Prioritize the
WM-visible memory mapping and the stock platform initialization order
over more DDR timer variants.

The captured Lapis FDT gives CONNSYS EMI base `0x85e00000`, with
Wi-Fi following the `0x2e0000` BT and `0x0a0000` GNSS regions.
The installed MediaTek driver calls the firmware EMI setup service
before the first power-on platform settings. The older ATF test
called it after WFSYS power-on and skipped WM when the nonsecure
mirror remained zero. Working Android also reads zero there.

The `LAPIS_WIFI_ATF_REMAP_PROBE` build requests the same service with
CONNSYS awake, firmware CRC verified, and WFSYS still held in reset,
before applying the existing platform settings. It logs the return
status and the mirror before and after. A zero return lets the
existing ROM probe proceed; the mirror is diagnostic only. This
variant uses the previous bit-18 configuration without the DDR
timer update, making the DDR sleep capture its comparison. It
restores the platform controls and returns through a full reboot,
since the firmware owns the effective remap state.

[Early ATF EMI capture](captures/lapis_wifi_atf_emi_2026-12-03.txt).
The service returned zero and the mirror remained zero. The first bus
transaction matched the DDR sleep comparison at 13 microseconds, with a
read at `0xf0380000` and PC `0x008001bc`. The following samples showed
WM executing in `0xf038xxxx`. Both the monitor and ROM index read
`0x1d1e` in the 200 ms sample, after reading zero at 100 ms. WM ended
at PC `0x00800108`; the DDR sleep comparison ended at `0x00801cac`
with both markers zero. The phone video shows `WM ROM reached idle`.

The probe verified WFSYS shutdown and restoration of the saved platform
and clock controls. The user confirmed restoration of the original
Slot A boot image after returning to Android.

The next Termux bundle is
`artifacts/.xnu27-wifi-ready-mobile/lapis-wifi-ready-mobile.tar.gz`.
The `LAPIS_WIFI_READY_PROBE` build uses the verified early ATF EMI
startup. The installed MT6878 driver's `wlanCheckWifiFunc` tests mask
`0x3` at chip address `0x7c0600f0`. Its AP-to-WF mapping table resolves
the selector to AP `0x18400120` and the read aperture to `0x18500000`.
The probe temporarily selects that address only after ROM idle, polls
for both bits for up to 2.5 seconds, and restores the WM debug mapping
before the existing shutdown sequence. This measures whether Ready
asserts without host firmware commands or DMA setup. The Android driver
calls `wlanDownloadFW` before its Ready check, so a timeout would leave
that host initialization sequence to investigate.

QEMU captured the probe banner and Android return prompt in pstore.
The actual Ready register read requires Lapis. After the phone test,
`finish.sh` saves `lapis-wifi-ready.txt` and restores the original
Slot A boot image, including when the reboot loses the pstore log.

[First WLAN Ready capture](captures/lapis_wifi_ready_2026-12-03.txt).
WM reproduced ROM idle (`MON=ROM_INDEX=0x1d1e`). The AP-to-WF selector
latched `0x7c0600f0`, and the final aperture read returned `0xdeaddead`.
The timeout label therefore does not establish the Ready state. The
probe verified restoration of the debug window, WFSYS, platform and
clock controls. The separate stock Slot A verification is pending.

The MT6878 `conn_host_csr_top.h` defines `CONN_ON_MISC` directly at
AP address `0x180600f0`, with the driver/firmware status in bits 2:0.
The revised `lapis-wifi-ready-direct-mobile` bundle samples the direct
register before WM reset release and polls it after ROM idle. It tests
the same `0x3` mask as the installed driver, distinguishes invalid bus
values from valid samples lacking Ready, and does not reprogram the
debug window to read the Ready register.

[Direct WLAN Ready capture](captures/lapis_wifi_ready_direct_2026-12-03.txt).
WM reached `0x1d1e` in both ROM markers by the 200 ms sample. Direct
`CONN_ON_MISC` read zero before WM release and the last valid sample
was still zero after the 2.5-second poll. The probe verified WFSYS,
debug-window, platform and clock restoration. The separate stock
Slot A verification is pending confirmation.

In the installed WLAN module, `wlanAdapterStart` obtains driver
ownership and initializes the adapter before `wlanDownloadFW` and
`wlanCheckWifiFunc`. The SoC's firmware callback points to
`wlanFwImageDownload`, which reads the release manifest and calls
`wlanFwImageSendStart`. That function submits init command `0x42` via
the driver's init-command path, which has a TX submission and RX reply
path. The bare ROM probe performs none of this host-side setup. The
capture establishes a zero Ready status after ROM idle and leaves the
required host steps to be isolated.

`tools/lapis_android_wifi_ready.sh` provides a Termux comparison on
stock Android through one manual Wi-Fi off/on cycle. It collects
`CONN_ON_MISC`, band-0 ownership status, and the available driver log
markers. The script uses vendor register reads and requires no reboot
or tracefs access. Compare the ownership and Ready values before
choosing the first host-interface probe.

[Android Ready comparison](captures/lapis_wifi_android_ready_2026-12-03.txt).
All 88 `CONN_ON_MISC` reads returned `0x3`, including the first sample.
The 88 band-0 `LPCTL` reads returned `0x0` 48 times and `0x4` 40 times.
The MT6878 `conn_host_csr_top.h` defines bit 2 as the synchronized
firmware-ownership field (`0` driver-owned, `1` firmware-owned). The
capture shows both ownership states with Ready already set. It has no
fresh WM startup or Ready log marker and therefore cannot locate the
Ready transition. The same AP register read zero in the bare shim.

The installed driver's init-command path enters `nicTxInitCmd` and
`kalDevPortWrite` to send the command. Its reply path enters
`halRxWaitResponse`, which checks the WPDMA RX pending count before
`kalDevPortRead`. The next shim test should first establish band-0
host ownership at ROM idle, then verify the command TX and reply RX
rings before submitting the firmware-start command.

The `LAPIS_WIFI_HOST_OWN_PROBE` variant runs after `ROM idle`. It reads
band-0 `WF_BAND0_LPCTL` at `0x18060010`. If bit 2 shows firmware
ownership, it pulses bit 1 and waits up to 100 ms for host ownership.
If the host already owns the interface, it proceeds with reads alone.
While the host owns it, the probe captures WFDMA global configuration
and TX15, TX16 and RX0–RX3 base, count and indices, then repeats the
direct Ready poll. It does not program rings or submit a command.
When the probe changes ownership, it pulses bit 0 to return ownership
to firmware before the existing shutdown and full reboot path.

The Termux package is
`artifacts/.xnu27-wifi-host-own-mobile/lapis-wifi-host-own-mobile.tar.gz`.
After the test, photograph the `OWN` and `WLAN` lines before Power.
Run `finish.sh` in Android to restore stock Slot A and collect
`lapis-wifi-host-own.txt`.

[Host ownership capture](captures/lapis_wifi_host_own_2026-12-03.txt).
WM reached ROM idle. Band-0 `LPCTL` read `0x4` before the request,
`0x0` with host ownership, and `0x4` after the return pulse. The final
valid `CONN_ON_MISC` sample was `0x1` after the host claim, compared
with `0x0` in the direct Ready probe and `0x3` on working Android.
The full Ready mask did not assert in the observed window.

The WFDMA register window returned `GLO_CFG=0x1010b870`. TX15, TX16
and RX0–RX3 each had base zero, count `0x200`, and both indices zero.
These are register readbacks before host ring initialization. The
probe verified the debug-window, WFSYS, platform and clock restoration.
The separate stock Slot A verification is pending confirmation.

The SoC map labels hardware TX15 as AP CMD, TX16 as firmware download,
and RX2 as AP EVENT (`soc7_0_wfmda_host_tx_group`,
`soc7_0SetRxRingHwAddr`). Before sending `0x42`, verify the init-mode
software port mapping and the programmed TX and event RX ring registers,
including DMA address extension and index initialization.

The `LAPIS_WIFI_RING_PROBE` build exercises TX15 and RX2 programming
after obtaining host ownership. It requires the observed idle baseline:
DMA enable and busy bits clear, both ring bases and indices zero,
and both count registers `0x200`. It temporarily points each ring at a
64-entry table within shim memory below 4 GiB. The expected count is
`0x40` with address-extension bits zero, and the CPU indices are zero
for TX and `0x3f` for RX, as in the vendor initialization sequence.
The probe checks both device indices stay zero, reads back the staged
registers and restores and verifies the idle ring configuration.
DMA stays disabled and no firmware command is issued. A verified
result establishes register programming only. DMA address translation,
descriptor fetches and the init command port remain to be verified.

The Termux bundle is
`artifacts/.xnu27-wifi-wfdma-rings-mobile/lapis-wifi-wfdma-rings-mobile.tar.gz`.
Photograph the `WFDMA` result before Power. `finish.sh` collects
`lapis-wifi-wfdma-rings.txt` and restores stock Slot A on Android.

[WFDMA register capture](captures/lapis_wifi_wfdma_rings_2026-12-03.txt).
After ROM idle and the host ownership claim, TX15 read back base
`0x400160c0`, count `0x40`, and CPU index zero. RX2 read back base
`0x400164c0`, count `0x40`, and CPU index `0x3f`. Both device indices
read zero. `GLO_CFG` was `0x1010b870` before, during, and after, and
the probe verified restoration of both ring configurations. Ready
again ended at `0x1`, and ownership returned to firmware. The log
verifies the WFSYS/platform/clock rollback and ends at the reboot
prompt; the Termux stock boot verification is separate.

The installed module now confirms the firmware-start transport.
`wlanFwImageSendStart` passes nonzero init command `0x42`. Its init
helper reads the normal init command port at chip-info offset `0xa8`;
`asicConnac2xCapInit` sets that port to the `TX_RING_CMD` software
index 6 on AXI. The adjacent firmware-download port is index 7.
The installed SoC bus table maps these to TX15 and TX16 respectively.
`halRxWaitResponse` checks software port 1 (`RX_RING_EVT`), which
the SoC maps to hardware RX2. The remaining hardware milestone is
an actual DMA transfer through TX15 and matching RX2 completion
using validated DMA buffers and descriptors.

The Android runtime FDT assigns `wifi@18400000` to a 20 MiB
`shared-dma-pool` at `0x86b00000`. The vendor AXI setup attaches that
reserved memory and configures a 36-bit DMA mask. The SoC's active
WFDMA setup includes per-ring manual prefetch controls in addition to
the base/count/index registers. `tools/lapis_android_wifi_wfdma.sh`
captures the active stock GLO_CFG, TX15/TX16/RX2 and their prefetch
registers while Wi-Fi is on. The Ready reads at both ends of the
capture identify whether firmware was Ready during the snapshot.
Compare the resulting ring addresses with the reserved pool and the
prefetch values with the vendor initialization before enabling DMA
in the shim. The prior `0x4001xxxx` address readback established only
what the ring registers accepted.

For the active test, the installed `asicConnac2xFillInitCmdTxd` lays
out a 32-byte MAC TXD followed by a 32-byte init header. For firmware
start the command payload is two 32-bit words at offset 64, with
the start address zero on the LK-preloaded path. The expected reply
is init event 1 (`CMD_RESULT`), carrying the command sequence and
firmware status. Validate descriptor completion and reply fields
before using the Ready value to report command success.

[First Android WFDMA snapshot](captures/lapis_wifi_android_wfdma_2026-12-03.txt).
Wi-Fi was enabled and unassociated (`wlan0 down`). Both Ready reads
returned `0x3`, and `LPCTL=0x4` indicated firmware ownership at its
sample. `GLO_CFG` read zero, all three ring bases and prefetch controls
read zero, and only the TX16 count was nonzero (`0x200`). This capture
cannot establish the active DMA configuration or its address mapping.
The revised capture waits up to 20 seconds for both DMA enable bits
while the Android Wi-Fi network list is open. It records a fresh
GLO_CFG sample on each side of the ring reads, and reports how many
of those two samples saw both engines enabled.

[Android Wi-Fi settings WFDMA snapshot](captures/lapis_wifi_android_wfdma_scan_2026-12-03.txt).
Both GLO_CFG bookends returned zero, and Ready remained `0x3`. Every
ring base, count, index and prefetch control in this snapshot read
zero. The diagnostic again did not observe the driver with both DMA
engines enabled. Runtime DMA addresses remain unobserved.

Use the installed vendor initialization to recover the prefetch
configuration. The `soc7_0asicConnac2xWfdmaManualPrefetch` disassembly
clears `GLO_CFG` bit 15 and programs RX2 at `0x18024688` to
`0x00800004`, TX15 at `0x1802463c` to `0x02c00004`, and TX16 at
`0x18024640` to `0x03000004`. These are descriptor prefetch controls,
distinct from the DRAM ring-base addresses. The runtime FDT provides
the WLAN DMA pool. A bounded active shim probe can test device access
to a small verified portion of that pool and require descriptor
completion before treating an address as usable for DMA.

The `LAPIS_WIFI_DMA_PROBE` variant checks the live LK device tree for
the expected WLAN consumer, phandle and `no-map` DMA pool. It backs
up the last 260 KiB of that reservation and uses it for one TX15
descriptor and bounded receive buffers for the eight RX rings in
the vendor prefetch sequence. It requires host ownership, an idle
WFDMA, and empty baseline ring pointers before enabling DMA.

The probe submits `0x42` once with sequence 1 and the LK-preloaded
firmware arguments. The one-second poll requires TX descriptor
completion and checks RX2 descriptors for event type `0xe000`, event
ID 1, the matching sequence and firmware status. It records the DMA
indices and polls Ready separately. After stopping DMA it resets the
test ring indices and verifies restoration of the ring registers and
scratch contents. Failure to stop DMA triggers a full reboot before
the scratch area can be overwritten by the CPU during rollback.

The Termux bundle is
`artifacts/.xnu27-wifi-wfdma-active-mobile/lapis-wifi-wfdma-active-mobile.tar.gz`.
`finish.sh` collects `lapis-wifi-wfdma-active.txt` and restores stock
Slot A on Android. The descriptor and reply paths were exercised in a
host mock with reply and timeout cases. QEMU checks the logging path;
DMA, the live LK tree and firmware behavior require the phone.

[Active WFDMA capture on Lapis](captures/lapis_wifi_wfdma_active_2026-12-03.txt).
The live FDT passed the pool check and the probe used `0x87ebf000`.
TX15 advanced DIDX to `1` and set DDONE (`0xc0480000`), confirming
descriptor completion. RX2 advanced DIDX to `7` and at least one
descriptor reported DDONE with a 40-byte length (`0xc0280000`). The
parser did not recognize a matching init `CMD_RESULT`. After the
single submission, the direct Ready poll returned `0x3` for the first
time in the shim, versus `0x1` in the ownership and staged-ring runs.

The log verifies restoration of the DMA registers and scratch area,
return of firmware ownership, and WFSYS/platform/clock rollback. The
Termux stock boot verification is separate. The next diagnostic can
record the initial header words of completed RX2 buffers before
scratch restoration to identify the firmware event and its sequence.

`LAPIS_WIFI_RX2_TRACE` repeats the one-command active probe. After
the DMA engines stop and before scratch restoration, it records each
completed RX2 descriptor's index, status, and up to 48 bytes of its
buffer in little-endian 32-bit words. It skips incomplete descriptors
and bounds reads by the reported packet length. The existing reply
check still runs during the active transfer. The screen reports the
number of completed RX2 entries. The full header trace goes to pstore.

The Termux bundle is
`artifacts/.xnu27-wifi-rx2-trace-mobile/lapis-wifi-rx2-trace-mobile.tar.gz`.
`finish.sh` saves `lapis-wifi-rx2-trace.txt` and restores stock Slot A.

[RX2 header capture on Lapis](captures/lapis_wifi_rx2_trace_2026-12-03.txt).
TX15 completed and RX2 recorded seven done descriptors. The first
descriptor reported 36 bytes. After the 24-byte RX descriptor its
event header was `0x0007000c` (type `0x0007`, length 12), followed
by `0x00000101` (CMD_RESULT ID 1, sequence 1) and status zero. The
following six frames contained event ID 7, so they cannot satisfy the
command-result match. Ready again reached `0x3`. DMA state and scratch,
ownership and platform rollback verified. The stock boot restoration
is confirmed separately in Termux.

The parser now accepts the observed init event type `0x0007` alongside
`0xe000`, retaining the length, event ID and sequence checks. The
result build reports the firmware status on-screen and keeps the raw
RX2 trace in pstore. Its actual early-match exit remains to be tested
on the handset.

Replaying the seven captured descriptors against the corrected parser
accepted the command result and rejected the other events, mismatched
sequence and truncated lengths. The updated Termux bundle is
`artifacts/.xnu27-wifi-rx2-result-mobile/lapis-wifi-rx2-result-mobile.tar.gz`.
Its `finish.sh` saves `lapis-wifi-rx2-result.txt` and restores stock
Slot A.

[Corrected RX2 result on Lapis](captures/lapis_wifi_rx2_result_2026-12-03.txt).
TX15 and RX2 each advanced to device index 1. The corrected parser
matched the first RX2 frame (`0x0007000c`, `0x00000101`) and reported
firmware status zero. Only one RX2 descriptor completed before the
probe stopped DMA, verifying the early-match return on hardware.
`WLAN Ready` reached `0x3`, the DMA rollback verified, and firmware
ownership returned to `0x4`. After Android booted, ADB recovered the
log and verified the restored stock `boot_a` SHA-256 (`93887bd1…`).

The next firmware checkpoint is the runtime NIC capability query.
The installed Android driver's `wlanQueryNicCapabilityV2` submits
`CMD_ID_GET_NIC_CAPABILITY_V2` (`0x8a`) through the normal command
path and waits for `EVENT_ID_NIC_CAPABILITY_V2` (`0xec`) on the event
ring. The response carries capability elements. This requires
keeping WFDMA active after the `0x42` result, issuing a second
command with a fresh sequence, and consuming and replenishing RX
descriptors while skipping unrelated events. The init `CMD_RESULT`
parser is specific to the firmware start command.

After a verified runtime reply, add the Lapis station backend for
an initial scan and expose completion and results through Hakios's
existing `hakios_sta_ops` and Apple80211 layers. The reference
backend in `bsd/dev/board/wifi.c` brings up Qualcomm WCN6750;
the MediaTek transport and station operations belong in the Lapis
backend. Association, authentication, and Ethernet frame TX/RX
are subsequent checkpoints before DHCP can establish a usable link.

The `LAPIS_WIFI_CAPABILITY_PROBE` build keeps the verified WFDMA
session after `0x42`. With TX15's first descriptor done, firmware
status zero, and Ready at `0x3`, it submits `0x8a` as a normal
CONNAC2X command with sequence 2. The RX2 consumer returns completed
descriptors as it advances, including unrelated events. It checks
for event `0xec` with sequence 2, validates the capability element
lengths, and reports the element count and tag bitmap. It then uses
the active probe's verified DMA and scratch rollback path.

The wired test image is
`artifacts/.xnu27-wifi-capability/wifi-capability-probe.img`.
The command layout, RX wrap, matching and wrong-sequence responses,
malformed TLV, and Ready gate passed a host mock. The previous RX2
result configuration rebuilt byte-for-byte. The runtime capability
reply still requires the phone.

[Runtime capability response on Lapis](captures/lapis_wifi_capability_2026-12-03.txt).
The `0x42` init command returned status zero. TX15 completed the
64-byte runtime query (`0xc0400000`), and RX2 matched `0xec` with
sequence 2. The 584-byte event contained 25 validated capability
elements, with tag bitmap `0x7d777ff1`. Both RX entries were recycled.
Ready held at `0x3`, DMA and scratch restoration verified, and
ownership returned to the firmware. ADB recovered the capture after
Android booted and verified the original Slot A boot hash (`93887bd1…`).

The `LAPIS_WIFI_SCAN_PROBE` build follows the runtime capability
query with three normal TX15 commands. It activates AIS BSS 0 with
`0x11`, sends the stock 1192-byte `SCAN_REQ_V2` payload with `0x03`,
and deactivates the test BSS with `0x11` after the scan. The payload
specifies passive mode, zero probe requests, and a single 180 ms
dwell on 2.4 GHz channel 6. It uses the NIC capability MAC in the
BSS payload and does not log it. The installed BSS allocator starts
at broadcast WTBL entry 4 on a fresh context.

The probe recycles RX0–RX3 and matches `SCAN_DONE` (`0x0d`) on
RX2 by the scan sequence in the event body. A completed single
channel at firmware state 7 establishes scan completion. It logs
the aggregate firmware beacon count and RX counters. It does not
parse per-network results. A host mock verified the command payload,
sequence handling, early stop, timeout and BSS deactivation. The
wired image is `artifacts/.xnu27-wifi-passive-scan/wifi-passive-scan-probe.img`.

[First scan build on Lapis](captures/lapis_wifi_passive_scan_2026-12-03.txt).
The firmware-start and capability queries succeeded. The scan path
returned before submitting BSS activation. The final TX15 device
index was 2, but the log did not distinguish an earlier index read
from an unavailable or invalid MAC in the capability response.
DMA and scratch restoration verified, and ADB restored and verified
the original boot image after Android returned.

The retry waits up to 100 ms for TX15's device index to reach 2 after
descriptor completion. It logs a timeout and uses a locally
administered address for the temporary passive-scan BSS when the
firmware capability address is absent or invalid. A host mock
verified valid and missing capability addresses and the device-index
timeout. The wired image is
`artifacts/.xnu27-wifi-passive-scan-retry/Image.img`.

The retry showed a black screen and the phone returned to Android
after a long Power press (`ro.boot.bootreason=reboot_longkey`,
`sys.boot.reason=reboot,userrequested`). Android exposed no pstore
file for the retry. Its debuglogger copy contains the first scan
build, and the available LK lines show a kernel handoff without a shim
checkpoint. The evidence does not locate the failure or establish a
power-off. ADB restored and hash-verified stock Slot A.

The `LAPIS_WIFI_SCAN_BSS_PROBE` diagnostic keeps the completed
capability exchange and submits BSS activation and deactivation with
visible checkpoints. It bypasses the scan request and records both
TX descriptor outcomes before the normal rollback. The prepared image
is `artifacts/.xnu27-wifi-bss-only/wifi-bss-only-probe.img`.

[BSS-only result on Lapis](captures/lapis_wifi_bss_only_2026-12-03.txt).
The capability exchange still matched (25 elements, tags
`0x7d777ff1`). The probe submitted BSS activation on TX15 slot 2 and
deactivation on slot 3; both descriptors completed (`0xc04c0000`),
`RX2` advanced, and the DMA/scratch/WFSYS rollback verified. This
establishes that the firmware accepts the BSS commands. The scan
request itself has not yet been accepted on hardware.

The scan-v2 probe keeps that proven BSS path and adds the first real
`SCAN_REQ_V2` (`0x03`) submission with checkpoints before and after
it (`BSS activation TX complete`, `Submitting SCAN_REQ_V2`,
`SCAN_REQ_V2 TX <status>`, `SCAN_DONE received | not seen`). The
payload is the same stock 1192-byte passive request (channel 6,
180 ms dwell). The prepared image is
`artifacts/.xnu27-wifi-scan-v2/wifi-scan-v2-probe.img`, SHA-256
`daeeb7c237c36ac3d3ad279e3efc53b46e49c775523adae9de3b0b4f84e2d336`;
the artifact README records the exact build defines and the
install/restore sequence. The phone run is pending owner approval.

The first scan-v2 image was packed without `--android`, so after the
probe the shim's Android return path printed
`no Android kernel in this image` and waited. The phone was recovered
through fastboot: `fastboot flash boot_a` with the stock image, then
`fastboot reboot`; Android returned and `boot_a` verified as
`93887bd1…`. The corrected image embeds the stock Android Image at
`0x1c00000` (`--android`), so the probe can chainload Android after
`press Power`.

That first `--android` image also omitted the ATF/EMI/WM-timeline
defines that the BSS-only build used. Its pstore shows the fallback
path ending at `WM ROM idle timed out`, so it never reached WFDMA or
the scan. The rebuilt image uses the same full define set as BSS-only
(plus `SCAN_PROBE`) and its string set differs only by the new scan
checkpoints. `boot_a` was restored and verified before this rebuild.

The first scan-v2 phone run produced no shim log: the screen stayed
black and Android returned after a long Power press. The `LAPIS` line
had appeared, but the selection window was only 2 s, so the Volume
Down press arrived after `dual_pick()` had already chosen Android.
Probe builds now use an 8 s window (`WINDOW_MS` under
`LAPIS_DUAL_PROBE`) and the line reads
`Vol+ = iOS  Vol- = test 8s  (Android)`. The rebuilt image is
`artifacts/.xnu27-wifi-scan-v2/wifi-scan-v2-probe.img`, SHA-256
`daeeb7c237c36ac3d3ad279e3efc53b46e49c775523adae9de3b0b4f84e2d336`;
stock `boot_a` was verified before the retry.

The 8 s-window run reached the blue screen with text, then went black;
the following long Power press was a key reset, so pstore was lost. To
remove that dependency, the scan-reset build queues `SCAN_REQ_V2` and
calls `dual_reboot()` immediately, with no MMIO read after the
doorbell. The warm reset keeps DRAM, so the pstore console log survives
into the Android boot; the shim then chainloads the embedded Android
Image because Volume Down is released. This also avoids a possible bus
wedge on the first RX read. The image is
`artifacts/.xnu27-wifi-scan-reset/wifi-scan-reset-probe.img`, SHA-256
`89d89da8f43ef23440d0cf07e1d4fd784d019b396c0ef719bbabff7f376f2627`.
It does not poll `SCAN_DONE`, deactivate the BSS, or run the rollback;
the reset restores the hardware. The phone run is pending approval.

[Scan-reset result on Lapis](captures/lapis_wifi_scan_reset_2026-12-03.txt).
The warm-reset build reached `WM ROM reached idle`, acquired host
ownership, enabled WFDMA (`requested=54303c75 actual=54303c7d`), used
the local MAC, completed BSS activation, and wrote the
`SCAN_REQ_V2` doorbell (`SCAN_REQ_V2 queued; warm reset to Android`).
The self-reset preserved the pstore log and Android booted with
`ro.boot.bootreason=reboot` (a warm reset, not a key reset). This
establishes that the scan submission itself does not wedge the bus.
It does not yet establish whether the firmware accepted the scan or
produced `SCAN_DONE`/beacons, because this build skipped the poll.

The poll-reset build keeps the same bring-up and payload, polls the
bounded scan wait, logs `SCAN_REQ_V2 TX <status>`,
`SCAN_DONE received | not seen`, the event word and beacon count, then
warm-resets before the DMA-stop/rollback path. The image is
`artifacts/.xnu27-wifi-scan-poll-reset/wifi-scan-poll-reset-probe.img`,
SHA-256 `857cb8f9ea22a5ca23fd29cf6c3a6ebdb933d7a98845888a1b3b8f8d0449c061`.
The phone run is pending approval.

[Poll-reset result on Lapis](captures/lapis_wifi_scan_poll_reset_2026-12-03.txt).
The scan descriptor completed (`SCAN_REQ_V2 TX 0xC4E80000`; the
status length field is 1256 = 64 + 1192), but the firmware sent no
`SCAN_DONE` within 3 s and no beacons (`SCAN_DONE=0 beacons=0`). So
the command is transmitted; the payload or its flags are not yet
accepted as a scan.

The stock Android driver `wlan_drv_gen4m_6878.ko` is unstripped and
was pulled from `/vendor/lib/modules`. `scnSendScanReqV2` allocates
exactly 1192 bytes (`0x4a8`) and calls `wlanSendSetQueryCmd` with
command 3, set 1, length 1192. It fills `[0]` (sequence), `[1]`
(BSS), `[2]` (scan type), `[3]` (wildcard flag), `[6]` (DBDC/flags),
`[7] = 1`, `[1164] = 1`, and the channel-list fields at `[152]`,
`[154]`, `[156]`, `[158]`, `[159]`, `[160]`, `[161]`, `[224]`,
`[826]`, `[828]`, `[830]`, `[831]`. The passive payload left `[3]`
and `[6]` zero.

The active probe uses the MT6768 reference's proven field set
(`[2]=1` active, `[3]=1` wildcard, `[6]=2` DBDC scan disable,
`[158]=0` every channel, `[1164]=1`), extends the poll to 10 s, and
logs every RX descriptor seen during the scan (ring, event id, length,
sequence) so a mismatched `SCAN_DONE` is visible. The image is
`artifacts/.xnu27-wifi-scan-active/wifi-scan-active-probe.img`,
SHA-256 `4e695db17aea1778d0bf9f5ca4d5d7618132a6f7b0d39163da688984fc4462b3`.

[Active scan result on Lapis](captures/lapis_wifi_scan_active_2026-12-03.txt).
The current phone pstore capture matches this file byte for byte.
BSS activation and the 1256-byte command TX descriptor completed
(`0xc4e80000`). The 10-second window showed no `SCAN_DONE` or
beacon count. The warm reboot returned to Android. ADB confirmed
stock Slot A (`93887bd1…`). The probe did not identify whether the
firmware rejected the request or waited on another prerequisite.

[Successful stock Android scan trace](captures/lapis_wifi_android_scan_command_2026-12-03.txt).
With the installed module hash verified, an isolated tracefs
instance observed the stock command and completion without reading
SSID or MAC bytes. Android submitted legacy CID `0x03`, set=1,
BSS 0, scan sequence 4, version 1, and DBDC-disable flag `0x2`.
It used specified-channel mode with four channels, and zero explicit
dwell and timeout. This particular request used SSID type 4 and one
SSID. The firmware reported state 7, four channels and three beacons
about 381 ms after submission. Legacy command selection is therefore
confirmed on this module.

[Stock Wi-Fi power cycle through scan](captures/lapis_wifi_android_init_to_scan_2026-12-03.txt).
Temporarily disabling background scanning allowed the Wi-Fi radio to
power off. The power-on trace shows `conninfra_pwr_on(3)`, followed
402 ms later by the successful `wlanCheckWifiFunc(check=1)` in
`wlanAdapterStart`. The installed driver then submitted customer
configuration `0x70` (284 bytes), queried NIC capability `0x8a`, and
called `wlanUpdateBasicConfig` to send `0x02` (12 bytes). It then called
`wlanUpdateNetworkAddress` and sent an RRM capability command `0x5a`.
`wlanLoadManufactureData` followed. The driver sent two domain
commands `0x0f` (64 bytes each), 23 NVRAM commands `0x48` (1500 bytes
each), and nine country power-limit commands `0x49` (1472 bytes each).
The domain and power-limit commands were sent again before the first
scan. These are driver submissions, with dependencies still to be
established on the shim.

The first scan used BSS 0, sequence 1, flags `0x13` and 21 specified
channels. Its matching completion arrived after 1.044 s. The second
scan used sequence 2 and flags `0x2`, with a matching completion after
2.133 s. Use the separate stock scan command trace for decoded
completion fields. The startup trace recorded only completion
sequence numbers at verified offsets.

Disassembly of the installed module's `wlanUpdateBasicConfig` shows
a zero-initialized 12-byte payload. It writes a little-endian
adapter-sourced field at offset 1 and optional offload fields at
offsets 4 and 6 before submitting `0x02` without requesting a reply.
Capture those configuration fields before testing the command by
itself after NIC capability. Keep board NVRAM and regulatory values
tied to their stock data sources before using them for a radio scan.

The stock payload was captured at `wlanUpdateBasicConfig+0xb8` after a
Wi-Fi power cycle. Its little-endian words were `0x00000000`,
`0x00070007`, and `0x00000000`. The temporary Android tracing instance
was removed and background scanning was restored.

The `LAPIS_WIFI_BASIC_CONFIG_PROBE` build submits those 12 bytes as CID
`0x02` on TX15 slot 2 after a matched capability response and DIDX 2.
The completion criterion is descriptor DDONE and DIDX 3. The stock
driver requests no reply for this command, so the probe checks DMA
completion. It uses the existing DMA and WFSYS rollback and issues no
BSS or scan command. The packed image is
`artifacts/.xnu27-wifi-basic-config/wifi-basic-config-probe.img`,
SHA-256 `1a102686aca57bc544ef444635d2bd4f14580c91875ed830c55c5bfa9102ebe4`.
The existing active scan build remained byte-for-byte identical.

[Basic Config result on Lapis](captures/lapis_wifi_basic_config_2026-12-03.txt).
The capability reply again contained 25 elements. TX15 marked the
76-byte Basic Config packet done (`0xc04c0000`) and advanced to DIDX 3.
The probe verified the original WFSYS state and returned to Android.
ADB restored and hash-verified stock Slot A. This establishes DMA
completion for CID `0x02`; its effect on scanning remains untested.

The follow-up probe adds the captured Basic Config command before
the previous active scan. It requires the Basic Config descriptor
to complete and TX15 DIDX to reach 3 before activating BSS 0.
BSS activation and scan move to TX15 slots 3 and 4. The scan payload
and its embedded sequence 4 are unchanged, as are the ten-second
poll, RX diagnostics, and warm reset. The baseline active-scan and
Basic Config images still build byte-for-byte.

Prepared image: `artifacts/.xnu27-wifi-basic-scan/wifi-basic-scan-probe.img`.
SHA-256: `95d756924ed609ae4ed27b8f207aa4c2a46b0338e39f3d2c7885c67125237179`.

[Basic Config plus active scan result on Lapis](captures/lapis_wifi_basic_scan_2026-12-03.txt).
Basic Config completed (`0xc04c0000`, DIDX 3), BSS activation
completed, and the scan TX descriptor completed (`0xc4e80000`).
The ten-second poll showed no RX event and no `SCAN_DONE`.
Basic Config alone did not change the observed scan result.
The probe warm-reset to Android, and ADB restored and hash-verified
stock Slot A.

[Stock early customer configuration payload](captures/lapis_wifi_android_early_cfg_2026-12-03.txt).
The first `0x70` comes from `wlanAdapterStart` through
`wlanSetConnsysFwLog` and `connsysFwLogControl`. The stock module
submitted one string item `EnableDbgLog=1` (ASCII `0x31`) in the
284-byte command, then issued `0x8a` 37 microseconds later.
The key controls firmware logging. The shim already completes
capability discovery without it. An eventual firmware log capture
could use this setting for diagnostics. The later `0x70` submissions
and the separate domain and NVRAM commands still need their own
comparison for scan bring-up.

[Stock BSS and customer configuration before scan](captures/lapis_wifi_android_scan_cfg_2026-12-03.txt).
The later `0x70` packets carry feature keys in batches of four.
They include `AdapScan`, `DbdcMode`, station bandwidth, and VHT/HE
settings. Stock activates and deactivates a separate BSS 4 with
WTBL 4 during startup. Immediately before a scan on AIS BSS 0 it
activates BSS 0 with network type 0, own-MAC index 0, and WTBL 5.

[Stock scan header and fields](captures/lapis_wifi_android_scan_wire_2026-12-03.txt).
The stock directed scan used SSID type 4, one nonempty SSID, the
DBDC-disable flag, and an explicit channel list. The command header
matched the shim apart from the firmware command sequence counter.
`AdapScan` and `DbdcMode` were both set to the string `0x0`.

The directed 2.4 GHz probe keeps Basic Config and uses WTBL 5,
SSID type 4, a synthetic nine-byte SSID, and explicit channels
1, 6, and 11. It retains the previous ten-second poll and warm reset.
The previous Basic Config plus active scan image remains byte-for-byte
identical. New image SHA-256:
`79be5ea17578c856f79d4aefbe3fedad4764f4ff250928d452e9707c8eccaf3a`.

[Directed scan result on Lapis](captures/lapis_wifi_directed_scan_2026-12-03.txt).
Basic Config, BSS activation, and the scan command all completed on TX15.
No RX event or `SCAN_DONE` appeared in the ten-second window. The
probe returned to Android, and ADB restored and verified stock Slot A.

[Stock domain command payloads and NVRAM chunk sizes](captures/lapis_wifi_android_domain_nvram_2026-12-03.txt).
The two 64-byte `0x0f` packets use the legacy domain layout.
`rlmDomainSendPassiveScanInfoCmd` sets the 16-bit selector at offset
2 to 1. `rlmDomainSendDomainInfoCmd` clears it. Android sends the
pair once with country code zero during adapter startup and again
with the configured country after startup. The later enabled-channel
table differs from the startup table. In the same run
`wlanLoadManufactureData` sent 23 `0x48` packets of 1500 bytes,
containing 4863 source bytes in total before zero padding. The trace
did not capture calibration contents. A subsequent passive-scan probe
can use the board's stock channel policy to test the domain commands
separately from the NVRAM sequence.

The `LAPIS_WIFI_SCAN_DOMAIN_PROBE` build uses the second `0x0f`
pair, after Android applied the configured country. Its compiled
payloads matched both stock packets byte for byte. The probe requires
Basic Config and both domain commands to complete before activating
BSS 0 with WTBL 5. It then requests a passive scan on channel 6
with the existing ten-second timeout for observing an event and
warm reset. The previously tested directed build remained unchanged
byte for byte.

Prepared image: `artifacts/.xnu27-wifi-domain-scan/wifi-domain-scan-probe.img`.
SHA-256: `2e1b1a61b9482ede33976a48e48965148f5265761d5a4d873201960fad8cefd7`.

[Domain plus passive scan result on Lapis](captures/lapis_wifi_domain_scan_2026-12-03.txt).
Both `0x0f` TX descriptors completed (`0xc0800000`), taking DIDX to
4 and 5. BSS activation and the scan descriptor also completed.
The ten-second poll showed no RX event and no `SCAN_DONE`. The
phone warm-reset to Android, and ADB restored and hash-verified
stock Slot A.

The device has a 6146-byte `/mnt/vendor/nvdata/APCFG/APRDEB/WIFI`
file. The installed module's `wlanNvramBufHandler` copies a userspace
buffer into `g_aucNvram`.

[Stock calibration frame comparison](captures/lapis_wifi_android_nvram_compare_2026-12-03.txt).
Two Wi-Fi power cycles produced identical copies of all 23 full
1500-byte calibration payloads. The first 4863 bytes of `WIFI` have
the same chunk boundaries as the driver buffer, with 30 differing
bytes across frames 1, 2, 4, and 8 using zero-based numbering.
The comparison capture contains lengths and difference counts.

The `LAPIS_WIFI_SCAN_NVRAM_PROBE` image uses the verified effective
payloads from this device after the two domain commands. It waits
for TX completion and DIDX advancement for each packet before
reusing its DMA buffer, and gives commands consecutive sequence
numbers across TX15 ring wraps. It uses the same passive channel-6
scan as the domain-only probe. Calibration data are included through
a generated header in the private build directory.

[NVRAM plus passive scan result on Lapis](captures/lapis_wifi_nvram_scan_2026-12-03.txt).
All 23 NVRAM TX descriptors completed, covering 4863 source bytes
and ending at DIDX 4 after three TX15 wraps. BSS activation and
`SCAN_REQ_V2` completed on TX15. No RX event or `SCAN_DONE` appeared
in ten seconds. The phone warm-reset to Android and stock Slot A
was restored and hash-verified. The capture establishes command
delivery through DMA. The next comparison should trace the stock
firmware pre-calibration sequence and check whether it runs before
a successful scan.

[Stock PHY calibration restore before firmware start](captures/lapis_wifi_android_phy_restore_2026-12-03.txt).
The Android boot log showed the conninfra pre-calibration once at
boot. It sent tag 2 before a forced calibration (tag 1, command 1).
The firmware returned event `0x81`, status 0, and an EMI region of
`0x2b000` bytes at firmware address `0xf0b701a4`. Android backed up
that data. The installed module masks firmware EMI addresses to
the low 24 bits, giving offset `0xb701a4` within its mapped EMI region.

The radio disable/re-enable trace recorded a successful restore
from the backup, then initialization CID `0x08` with a 532-byte
payload, four TLVs and calibration tag 1, command 2. It waited for
initialization event `0x05`. The calibration reply had event
`0x82` and status 0. Android then sent CID `0x42`, checked Ready,
and later received scan completions. Before PHY restore it also
sent two init register-access requests (`0x03`) and one log time
sync (`0x09`). The shim's `0x42` tests skip this PHY path. The
trace establishes ordering but does not by itself show that PHY
calibration will fix scan. The restore request depends on the EMI
backup from the same board; the trace contains metadata only.

[Stock PHY packet layout and mapped EMI](captures/lapis_wifi_android_phy_packet_2026-12-03.txt).
The driver mapped a 12 MiB EMI window at `0x85e00000`. The boot
device tree reserves 13 MiB at that base. Android wrote the
calibration backup at physical `0x869701a4`, inside both ranges.
The stock restore request contained four TLVs: calibration, NVRAM,
common FEM, and LAA. The installed driver's packet builder uses the
same layout for commands 1 and 2, with only the calibration command
byte selecting force or restore.

The `LAPIS_WIFI_PHY_CAL_PROBE` image verifies the CONNSYS EMI and
Wi-Fi DMA reservations. It submits the captured board-specific
payload with command 1 before `0x42`, and requires the firmware's
`0x81` completion with status zero and the stock calibration area
before advancing. The test leaves the runtime configuration,
NVRAM, and passive scan stages in place. The NVRAM-only baseline
still builds byte-for-byte.

Image: `artifacts/.xnu27-wifi-phy-scan/wifi-phy-scan-probe.img`.
SHA-256: `23343447c3d4d2e544dee39905d7bb4bb7aa00d93471e9090950d9a20112b4e0`.

[PHY calibration probe result on Lapis](captures/lapis_wifi_phy_scan_2026-12-03.txt).
TX15 completed the 596-byte frame (`0xc2540000`, DIDX 1).
The RX indices remained zero on rings 0 through 3 throughout the
five-second wait. The probe did not reach `0x42` or scan. It
warm-reset to Android, and ADB restored and hash-verified stock
Slot A.

[Stock init command transport](captures/lapis_wifi_android_pre_phy_transport_2026-12-03.txt).
Both `0x03` packets before PHY calibration were reads, of
`0x88000000` and `0x88000004`. The PHY packet and `0x42` used the
same driver port 6 and command ring CIDX at `0x7c0243f8` (TX15).

[FEM then PHY probe result](captures/lapis_wifi_phy_fem_2026-12-03.txt).
The second probe adds the stock cold-boot FEM configuration request
first, with the three board-specific TLVs and no CAL TLV. Firmware
replied successfully on RX2, event `0x05`, tag 0 and status 0.
The following force-calibration packet completed TX (`0xc2540000`,
DIDX 2), but the RX indices showed no second response in five
seconds. The probe warm-reset before `0x42` and scan, and ADB
restored and hash-verified stock Slot A. The successful FEM reply
confirms the initialization command and response transport on the
shim. The remaining discrepancy is specific to the force path
or its power-on prerequisites.

FEM probe SHA-256:
`6b1458de0935b3a079da8fc36db150cb165c2f1fe05957b1fac8b4a33f6eea71`.

The `LAPIS_WIFI_PHY_RESTORE_PROBE` build uses a 176128-byte
calibration image captured at the stock driver's EMI write on two
radio startups. All 172 1024-byte slices matched. The compiled
calibration image matched those captures byte for byte.
The probe runs the successful FEM exchange, copies the data to
`0x869701a4` inside the validated CONNSYS EMI reservation, verifies
the entire region by readback, and issues PHY command 2. It requires
event `0x82`, status zero, and the expected EMI address and length
before firmware start. The previous FEM probe still builds
byte-for-byte.

Image: `artifacts/.xnu27-wifi-phy-restore/wifi-phy-restore-probe.img`.
SHA-256: `08a136dda2a55dadb4cd66f11df362d74cb4084926bd2d0dfb95eb871ed01964`.

[PHY restore plus passive scan result on Lapis](captures/lapis_wifi_phy_restore_scan_2026-12-03.txt).
All `0x2b000` EMI bytes verified. FEM and restore both responded on
RX2. Restore returned `0x82`, status 0, firmware EMI address
`0xf0b701a4`, and length `0x2b000`, matching stock Android.
The subsequent firmware start, capability, domain, NVRAM, BSS,
and scan TX stages completed. No `SCAN_DONE` arrived in ten
seconds. The calibration restore is now confirmed in the shim.
The phone warm-reset to Android and ADB restored and hash-verified
stock Slot A.

[Calibrated directed scan on Lapis](captures/lapis_wifi_phy_directed_scan_2026-12-03.txt).
The same PHY restore succeeded. BSS activation and the directed
scan on channels 1, 6, and 11 completed on TX15. No `SCAN_DONE`
arrived in ten seconds. The preceding passive-scan image still
builds byte-for-byte.

[Stock DBDC and country power command timeline](captures/lapis_wifi_android_rf_policy_2026-12-03.txt).
After NVRAM, stock sent a 36-byte DBDC setting (`0x28`) with
DBDC disabled, command version 1, and otherwise zero fields.
Stock sent nine 1472-byte power-limit packets (`0x49`) at
startup and another nine after applying the current country.
Only one corresponding packet matched between the two batches.
The follow-up probe adds the captured DBDC command and the
configured-country batch before BSS activation. The compiled
power payloads matched the capture.

RF policy image SHA-256:
`7a5607898c71b00b1e6548ffc8957dc8d796070516aae5b29f56fd6de6e448ec`.

[Stock RF policy plus directed scan result on Lapis](captures/lapis_wifi_rf_policy_scan_2026-12-03.txt).
PHY restore succeeded. The DBDC setting and all nine configured-country
power packets completed on TX15, ending at DIDX 0. BSS activation
and `SCAN_REQ_V2` also completed. No `SCAN_DONE` appeared in the
ten-second window. The phone warm-reset to Android and stock Slot A
was restored and hash-verified.

### Wi-Fi checkpoint for the next session

Paused after the RF policy directed-scan probe on 2026-12-03.
The board's PHY calibration restore returned `0x82` with status 0.
The last probe completed DBDC setup, all nine country power-limit
TX packets, BSS activation and scan TX. Both passive and directed
tests still lack `SCAN_DONE`. Android boot completed, Wi-Fi reconnected,
and the original `boot_a` SHA-256 was verified.

Resume by identifying the stock firmware logging buffer and how
the driver reads it after `EnableDbgLog=1` (CID `0x70`). Then capture
firmware diagnostics around the shim's existing `SCAN_REQ_V2` using
the RF policy image as the behavioral baseline. Keep board-specific
calibration data in the private build artifacts.

### Wi-Fi firmware log snapshot build

The stock WLAN module's `fw_log_wifi_read` calls
`connsys_log_read_to_user`. The stock conninfra tables confirm the
MT6878 Wi-Fi log allocation at CONNSYS EMI + `0xb00000`, size
`0x30000`, with 128 KiB primary and 32 KiB MCU rings.

The opt-in `LAPIS_WIFI_SCAN_FW_LOG_PROBE` build uses the RF-policy
directed-scan baseline. It checks both ring headers before scan TX
and after the bounded scan wait. When metadata is valid in both
snapshots, it reports producer movement modulo the ring and at most
32 newly visible bytes per ring in pstore. It does not set
`EnableDbgLog`, initialize EMI, or advance the read cursor, so a
missing header or unchanged producer does not prove logging is broken.
If no initialized producer is visible, use the stock log-handshake
and CID 0x70 as the next separate test, not a scan-parameter change.

Both variants compiled. With the flag off, the raw Image matched the
previous RF-policy raw Image byte-for-byte. The opt-in boot image was
packed from hash-verified stock boot but not loaded on the phone.
Private build: `artifacts/.xnu27-wifi-fw-log.jTFmsA/wifi-fw-log-snapshot-probe.img`, SHA-256 `4df8861cad4f8f36d357115c1c3096d4766f454d4584d3d8e4cc627209c0fefe`.

### Wi-Fi firmware log snapshot on hardware

[Capture, 2026-12-03](captures/lapis_wifi_fw_log_snapshot_scan_2026-12-03.txt).
Both EMI headers matched the stock layout, with valid read and write
indices. The primary producer stayed at `0x19a24`, MCU at `0x7700`,
with no observed change across the bounded scan wait. Calibration
restore succeeded; scan TX completed, but there was no `SCAN_DONE`
or beacon. This probe did not enable debug output; zero change is
not evidence that the firmware did not process the command.
Android completed boot, and the original `boot_a` was restored
and hash-verified. Next run: add the stock `EnableDbgLog=1` request
(CID `0x70`) as the isolated change, then repeat the snapshots.

### Wi-Fi late EnableDbgLog on hardware

[Capture, 2026-12-03](captures/lapis_wifi_fw_log_enabled_scan_2026-12-03.txt).
The opt-in `LAPIS_WIFI_SCAN_FW_LOG_ENABLE_PROBE` adds the stock
284-byte string command (CID 0x70) after RF policy and before BSS
activation, using one extra TX descriptor. The scan payload and
ten-second wait are unchanged, and the flag-off build matched the
previous snapshot Image byte-for-byte. Test boot image SHA-256:
`64c9d67faa8f9d8c1b57fcb0257845a843be610624d9f93dee386d355b739d22`.

On lapis, the DMA descriptor completed (`0xc15c0000`, DIDX 1),
which does not establish that firmware accepted or applied the
setting. Primary producer `0x10833` and MCU producer `0x7700`
did not move around either CID 0x70 or the scan. Scan TX completed
without SCAN_DONE or beacons. Android completed boot and original
boot_a was restored and hash-verified.

Next comparison: use stock's early ordering (CID 0x70 before 0x8a)
and confirm the firmware-side log handshake instead of interpreting
descriptor completion as command acceptance. Keep scan parameters
unchanged until the log path is observable.

### Wi-Fi early EnableDbgLog on hardware

[Capture, 2026-12-03](captures/lapis_wifi_fw_log_early_scan_2026-12-03.txt).
The opt-in early build moves CID 0x70 just ahead of capability query
0x8a and retains the same directed scan payload. The build with the
early flag off matched the previous late-enable Image exactly. The
early test boot image SHA-256 is
`7a1281e48fb0b5e53725a138d64aae4ba5587211cbd9122b7ed5688d3f79ba60`.

On hardware, CID 0x70 TX completed and the following capability
reply matched. AP readiness marker was present; this marker is
written by the host, not a firmware ACK. The primary producer,
MCU producer, and IRQ counter stayed at `0x19bdb`, `0x7700`, and
`0xba` respectively across those commands and the scan window.
Scan TX still completed without SCAN_DONE or beacons. Android
completed boot and the original boot_a was restored and hash-verified.

Next: use working stock Android as a positive control for the exact
Wi-Fi log region. Check whether producer/IRQ activity is observable
during a controlled Wi-Fi startup and correlate it with conninfra
log initialization and firmware start before changing the shim again.

### Stock Android Wi-Fi log positive control

[Capture, 2026-12-03](captures/lapis_wifi_stock_fw_log_control_2026-12-03.txt).
On OS4.0.11.0.XPPMIXM, one Wi-Fi off/on cycle over USB recorded
460,275 bytes in the stock driver's primary EMI-ring-to-cache
messages over the 8.19 seconds after enable. The first 105,133-byte
read was logged about 0.81 seconds after the enable mark. These are
observed copied-byte samples, not an exact producer index or per-scan
trace. The phone reconnected 2.16 seconds after enable. The boot ID
and original boot_a SHA-256 were unchanged.

Source distinction: stock conninfra updates the IRQ counter at header
+0x30 from the host's scheduling/interrupt path; its being flat in
the shim is not independent evidence that firmware was silent.
The host also publishes EMIFWLOG at +0x38. The stock primary-ring
readouts are the positive evidence of data production. The MCU
cache reported full during the transition, so no MCU-byte count
can be inferred. The shim had no observed primary write-index
advance; stock logging is active, but this comparison does not
isolate the cause or prove a particular scan generates logs.

Next compare host-side log initialization/lifecycle and notification
handling against stock, then validate actual producer movement.
Do not change scan fields or interpret the host-ready marker as
firmware command acceptance.

### Wi-Fi firmware-log lifecycle comparison

Stock conninfra maps the full Wi-Fi allocation, fills the backing
area, clears the common header and each ring subheader, sets host
resume state, and writes descriptors and guard bytes. Only after the
host cache/reader setup does it publish EMIFWLOG. In the stock
WLAN module, `fw_log_wifi_inf_init` calls `connsys_log_init` and
registers the event callback. The soc7_0 FW-log ops have a handler
but no per-start init callback in the reference source. A simple
Android Wi-Fi toggle need not recreate the ring allocation.

The driver handles CCIF software-interrupt bit 0 as a firmware-log
notification. The stock WLAN module contains the CCIF receive-status
path and the calls into conninfra; conninfra then schedules the log
worker and can drain ring data to cache. The shim was only reading
the shared EMI area and does not run that host worker. This does not
prove an unacknowledged notification explains the flat producer.

The opt-in lifecycle probe records AP state, IRQ count, ready marker,
guard validity and producer index immediately before WM release and
alongside the existing active snapshots. It performs no new writes
to EMI, does not access or acknowledge CCIF, and leaves scan fields
unchanged. Both variants compiled; flag-off Image matched the early
EnableDbgLog raw Image byte-for-byte. Packed local image (not yet
booted): `artifacts/.xnu27-wifi-log-lifecycle.vskWDN/wifi-fw-log-lifecycle-probe.img`, SHA-256 `3e58ed5bd39ae0225650179719cbb45ec8d5c754898174ea7521fcd1a856ce1d`.

Next use the snapshots to tell inherited/stale ring state from a
valid descriptor and changed producer. If the layout is intact but
the producer stays flat, verify the CCIF address translation on this
build and sample notification status before considering an ACK test.

### Wi-Fi firmware-log lifecycle hardware result

[Capture, 2026-12-03](captures/lapis_wifi_fw_log_lifecycle_scan_2026-12-03.txt).
Before releasing WM, inherited AP state was 1, EMIFWLOG was present,
and both descriptors and 32-byte guards matched stock. Primary
producer was 0xccc2. After WM startup and PHY restore, but before
EnableDbgLog, it was 0x11557, a modulo advance of 0x4895 bytes
(18,581). The primary reader pointer was still 0xccc2, the MCU
producer stayed 0x7700, and the host IRQ counter stayed 0x1d6.
Primary producer did not advance further during CID 0x70, the
matched capability reply, or the subsequent scan wait. Scan TX
completed but no SCAN_DONE or beacons were recorded. Android
rebooted, Wi-Fi reconnected, and stock boot_a was hash-verified.

The primary ring can receive fresh startup logs in the shim.
Do not reset/reinitialize the ring merely to make logging work.
Next capture a bounded copy of the newly produced startup records
and sample the verified CCIF receive-status/notification path
without acknowledging bits, before trying another scan tweak.

### Wi-Fi startup log export (first hardware run)

The staged-copy probe reproduced the pre-WM producer 0x1ab49 and
post-startup 0x1f3de: the same 18,581-byte advance as before, and
no later move during the scan. Ramoops retained the export markers,
but the staged-copy export reported zero bytes, so there is no
startup payload to decode from this run. SCAN_DONE was absent.
Android completed boot and stock boot_a was restored and verified.
Raw test console remains in the private startup-bytes build folder.

Rebuilt the probe to emit directly from the primary ring after the
unchanged scan wait, with a 24 KiB cap and a producer/consumer
recheck. For a valid startup-only capture, compare the dump's
reader against the recorded pre-WM producer and require the END
marker and matching byte count before decoding; reject UNSTABLE.
The direct image was built and pack-verified but not booted.
Private test image:
`artifacts/.xnu27-wifi-startup-direct.zGuLwJ/wifi-fw-log-startup-direct-probe.img`.
SHA-256 `57ffed6a3cf51738bd06b6d19fd771f7d40568bb1cbaf90a3c891bbed5bb7bf7`.

### Wi-Fi direct startup log capture

On lapis, pre-WM producer and dump consumer both equaled 0x7ef6.
The final producer was 0xc78b; export ended cleanly with all 18,581
new bytes (0x4895) and no observed new bytes during scan. The private
startup-fwlog.bin and startup-fwlog-summary.txt are in the direct
startup build folder. Blob SHA-256:
`3c07b71525c95bba98b8493e0f2c96e340c8d1e3816d7fc07e59b78e54a70b53`.

The stock-format parser decoded 260 consecutive, readable
0x55000062 text frames with no gaps. The tail reports calibration
complete with backup data, antenna selection and WFSYS SCIF
context initialization, then ends at `scif_state_transit master 0->1`.
No explicit error/assert/timeout string was found in this captured
window. This is a last visible log marker, not evidence that SCIF
hung: the later capability query replied and scan TX completed, but
SCAN_DONE was absent. Android completed boot and original boot_a
was restored and hash-verified.

Next compare the same stock firmware startup sequence beyond
SCIF master 0->1 and correlate it with host notification and scan
completion, retaining only relevant sanitized local log excerpts.

### Stock firmware log after SCIF

[Sanitized comparison](captures/lapis_wifi_stock_scif_compare_2026-12-03.txt).
The vendor logger already holds the Wi-Fi log device and was recording
to its own local file. A direct read returned zero, so the stock
comparison used a bounded copy of that existing Wi-Fi-only file;
the raw file stays in the private build folder. No logger service
or log mode was changed.

Both stock startup excerpts show the same SCIF master 0->1
transition as the shim, then continue to TXM settings and
`wsysCfgChipCap6GCap` capability configuration and routine
MAC/PHY statistics. One then shows decoded NVRAM TLVs. Stock
recorded scan completion ~1.69 s after Wi-Fi enable in the
controlled run. The raw logger excerpts are not independently
time-aligned to that exact scan. Android reconnected and its boot
ID and stock boot_a checksum stayed the same.

SCIF master 0->1 is normal startup, not a firmware error. Next
align the post-capability host commands against the known-good
trace: the shim sends Basic Config but does not replay the
later stock 0x70 customer feature batches or the 0x5a RRM command.
Treat these as candidates to isolate, not a proven cause.

### Two stock scan features isolated for A/B

On Android OS4.0.11.0.XPPMIXM, the installed WLAN module hash matched
the reference capture. A temporary trace restricted to the two
feature-send call sites inside wlanFeatureToFw captured ten complete
284-byte CID 0x70 payloads (40 items), not general device traffic.
Trace hooks were removed; the background-scan setting was restored,
Wi-Fi reconnected, and boot ID and original boot_a were unchanged.
The raw feature packets stay in private artifacts, SHA-256
`372fb7ce1f65c63952d5e49d7fe7079e1b3abc4db3ffa2117b3f980bec49708e`.

Both `AdapScan` and `DbdcMode` were explicitly sent as `0x0`.
The opt-in probe reuses exactly those two stock item records in one
well-formed set command before BSS activation. It deliberately does
not replay the full customer-settings batches, including unrelated
security options. The scan request and radio power policy are
unchanged; the BSS/scan TX slots advance once to accommodate the
extra packet. The flag-off raw Image matched the prior direct log
probe exactly. Probe built and pack-verified but not booted:

- `artifacts/.xnu27-wifi-scan-cfg-ab.0R7g87/wifi-two-stock-features-probe.img`
- Image SHA-256: `951aa51b80a1cb51c14a3625614f34dbd2f156875ccf9045c1588dd00b3bf4a1`
- Two-item payload SHA-256: `a46e561c78fa8b7a0ea39b423dd88eb94469a8e12a1ca3d9989e9eae0016f851`

### Two stock scan features on hardware

[Capture](captures/lapis_wifi_two_stock_features_2026-12-03.txt).
The extra stock two-item CID 0x70 packet completed on TX15
(`C15C0000`, DIDX 2). This is transport completion, not a
firmware ACK. BSS and the same scan TX completed. No SCAN_DONE
or beacons arrived; the primary producer did not move after
the pre-EnableDbgLog snapshot. The log window contained 20,897
bytes before these settings; 259 of the previous capture's 260
records were also present, and the last marker remained SCIF
master 0->1. The extra early text cannot be attributed to the
later settings. Android completed boot and the original boot_a
hash was verified after restoration.

Do not repeat this two-feature change alone. Next compare the
stock host/firmware response path with the shim after scan TX,
looking for pending notification bits or RX completion without
changing the request or sweeping more feature settings.

### Android scan completion receive path

[Stock trace](captures/lapis_wifi_stock_rx_path_2026-12-03.txt).
A normal Android scan produced CID 3 followed by raw event ID 0x0d
after 2.215510 s. Event length was 488, RXD word 0 was 0x38000200
(512 bytes including 24 bytes of RX header), scan payload sequence
was 3, state 7, version 4, and the event reported ten beacons.
The immediately preceding non-data receive dispatch had software
port 1. The soc7_0 mapping associates this event port with hardware
RX ring 2; the raw event then reached scnEventScanDone. The
handler's argument is the event payload, so sequence is decoded
from the raw event probe, not that handler's byte +12.
Temporary trace hooks were removed.

The shim already watches hardware RX2 and its type/length parser
rules agree with this raw event (with its own scan sequence).
The last two-feature run did not report a received descriptor
after the scan was submitted. To localize the difference, the
opt-in RX state probe snapshots WFDMA interrupt status/enable,
CIDX/DIDX, next descriptor word and processed counters on all
four rings before scan submission and after the wait. It reads
these registers only, does not ACK interrupts, and does not
change the request. The flag-off Image matched the last probe
byte-for-byte. The new image was pack-verified but not booted:
`artifacts/.xnu27-wifi-rx-state.w1Hsmb/wifi-scan-rx-state-probe.img`
SHA-256 `21b39e3ebec4b75f87e9a79991ad7754e77ee4cef7255ffb2db9d00eb3919a84`.

### Scan RX state on hardware

[Read-only RX snapshots](captures/lapis_wifi_scan_rx_state_2026-12-03.txt).
Between scan submission and the end of the 10-second polling window,
all four rings kept their CPU/device indices and next descriptor
word unchanged. Hardware RX2 stayed CIDX 4, DIDX 5, next slot 5
with word1 0x09300000 (DDONE clear). Processed count was zero on
all monitored rings. INT_STA 0x08000004 and INT_ENA 0x20000000
were already present before scan TX and did not change; do not
ascribe the preexisting status bits to this scan. Scan TX completed
but there was no DMA-visible SCAN_DONE or beacon. Android
completed boot and the original boot_a hash was restored/verified.

This rules out simply discarding a delivered response in the shim
parser on this run, not whether firmware emitted a response that
was blocked before DMA. Next compare the confirmed early control
reply path against the scan command path. In particular stock
soc7_0 config enables both MCU2HOST and TRX masks, while the shim
capture showed only the MCU2HOST enable bit. Compare the stock
status ACK and host ownership lifecycle before changing anything;
merely enabling an interrupt is not proven to fix DMA delivery.

### Stock scan interrupt acknowledgment and ownership

[Stock scan IRQ trace](captures/lapis_wifi_stock_irq_ownership_2026-12-03.txt).
One successful stock scan requested driver ownership (LPCTL write
2) after the command was queued. Android acknowledged command TX
completion by writing 0x08000000 to WFDMA INT_STA, acknowledged
RX2 with 0x00000004 shortly before the raw SCAN_DONE handler,
and returned ownership to firmware only afterward (LPCTL write
1). Keeping host ownership through the scan is therefore not,
by itself, a mismatch in this trace. The prior shim had both
completion bits already latched before scan and did not clear
them. Temporary trace probes were removed.

The opt-in ACK comparison applies one stock-style W1C operation
immediately before scan: only already-pending bits 2 and 27.
It reads INT_STA again to check whether they cleared and retains
the before/after RX snapshots. It does not change interrupt masks,
ownership, the scan payload, or other statuses. The flag-off raw
Image matched the previous RX-state baseline byte-for-byte. The
new probe was built but not flashed or run:
`artifacts/.xnu27-wifi-stale-irq-ack.MewVGW/wifi-stale-irq-ack-probe.img`
SHA-256 `e46b6ef81767b7db4aacadd65ab0782c6edc586462fbb4f37cf909763dc7aed6`.

### Stale interrupt acknowledgment on hardware

[ACK and RX capture](captures/lapis_wifi_stale_irq_ack_2026-12-03.txt).
W1C 0x08000004 visibly cleared INT_STA to zero immediately before
the scan. During the unchanged 10-second wait, only the TX
completion bit 0x08000000 reasserted. RX2 did not reassert, and
all four RX index/descriptor snapshots were unchanged with zero
processed. No SCAN_DONE or beacons appeared. Stale IRQ status
does not explain the missing response in this probe. Android
completed boot and original boot_a was restored and hash-verified.

Next isolate whether the normal control path still responds after
the scan by sending the previously verified read-only capability
query as a separately indexed and sequence-matched control after
the scan window. A reply would distinguish a scan-specific
failure from a generally stalled control path; no reply would
warrant further investigation of firmware/DMA state before
tweaking scan configuration.

### Capability control after scan on hardware

[Control capture](captures/lapis_wifi_postscan_cap_2026-12-03.txt).
The opt-in control did not change the original scan. It reissued
the same read-only 0x8a query after the scan's ten-second window,
using the retired capability buffer, a new TX slot and sequence
0x2d. Baseline Image was byte-identical with the flag off.
Probe image SHA-256:
`ddf3e5ca25243131f7cb1476a59e6fe464da8bc06961197e169d43e99dda84d4`.

The initial capability query matched on the same boot. The scan
produced no SCAN_DONE. The later capability control completed TX
(0xc0400000; DIDX 5) but no capability event was observed during
its three-second window: event ID, length and elements stayed
zero, and no late SCAN_DONE arrived. Thus the response problem
is not limited to scan events by the end of this sequence.
The result does not establish that the scan caused the loss.
Android completed boot and original boot_a was restored and
hash-verified.

Next bracket the loss using the already-matched query as a
read-only checkpoint between configuration stages (Basic Config,
domain, NVRAM, RF policy, BSS) and before the scan, rather than
changing scan fields. Prefer collecting multiple ordered
checkpoints in one boot while keeping each reply uniquely
sequence-matched.

### Capability stage checkpoints on hardware

[Checkpoint capture](captures/lapis_wifi_cap_checkpoints_2026-12-03.txt).
The opt-in build inserted individually sequenced 0x8a checks:
early repeat before Basic Config and after Basic Config, domain,
NVRAM, RF policy, two stock features, and BSS activation. The
flag-off baseline matched the prior post-scan Image. Probe boot
image SHA-256:
`608b8a05daf4dc27bad43d07af584a74b29bcfec3040ed41d33a381786090ff8`.

All seven pre-scan checks matched with 25 TLVs each (sequence
0x06, 0x08, 0x0b, 0x23, 0x2e, 0x30, 0x32). The scan TX completed
without SCAN_DONE. The sole RX descriptor processed during the
window was already pending before the scan and carried ID 0x07,
not scan event 0x0d. The post-scan 0x8a at sequence 0x34
completed TX but did not receive a reply. Stock boot_a was
restored and hash-verified.

Loss is bracketed between the successful post-BSS query and the
failed post-scan query. The remaining variables include the scan
command and elapsed wait. Next run a matched no-scan control:
keep post-BSS checkpoint and the same ten-second interval but
omit the scan request, then issue the same capability query.
Do not attribute the loss to SCAN_REQ_V2 until that timing
control distinguishes the two.

### Ten-second no-scan control on hardware

[Idle control capture](captures/lapis_wifi_idle_cap_control_2026-12-03.txt).
The flag-off Image matched the sequential checkpoint baseline.
Image SHA-256:
`759596a999ef9618e7736fdbb161c1a84fb0481d7ad321c73c0e91b74678935c`.

All seven preceding capability checks still matched. After BSS
activation and the same stale-IRQ acknowledgment, the shim omitted
SCAN_REQ_V2 and polled the RX rings for ten seconds. RX2 continued
to deliver traffic (28 descriptors drained in the interval).
The final 0x8a used the same on-wire sequence 0x34 as the failed
post-scan control; because the scan descriptor was omitted it
occupied the preceding physical TX slot. It returned a matching
0xec event with 25 TLVs. The original boot_a was restored and
hash-verified.

The paired result strongly links the loss of replies to the scan
path, rather than elapsed time or the pre-scan configuration
alone. It does not prove a firmware crash or pinpoint a field.
Next compare a full stock accepted scan payload against the shim
byte-for-byte, redacting SSIDs/addresses and separating naturally
variable fields from semantic differences. Keep the measured
control available before changing one field group.

### Matched stock scan payload and channel-list comparison

[Masked comparison](captures/lapis_wifi_stock_scan_payload_compare_2026-12-03.txt).
Captured 200 selected bytes of the 1192-byte scan structure
at the stock driver's scan-specific send call. SSID text,
MAC/BSSID storage, IE content, and unused padding were excluded
in the probe, not simply hidden after saving. Both directed
stock requests had sequence-matched SCAN_DONE. The first used
flags 0x13; the second used flags 0x02, like the shim. Apart
from dynamic sequence, every compared byte in the second stock
request matched the shim's semantic model except the explicit
channel count and pairs. Both stock requests used 21 pairs;
the shim used three. No conclusion is made about masked bytes.
Temporary probes were removed, scan-availability setting was
restored, Android did not reboot, and Wi-Fi reconnected.

An opt-in probe changes only the channel list/count to the 21
pairs observed in the successful 0x02 request, retaining the
synthetic SSID, country/domain and power policy, and capability
checkpoints. Flag-off Image matched the prior scan-checkpoint
baseline byte-for-byte. Packed but not flashed:
`artifacts/.xnu27-wifi-stock-channels.4oCWKz/wifi-stock-channels-probe.img`
SHA-256 `879bc3b5d90f6b4c1e8abc04ac840fb8b593e76ac7bf1d15b7fb1a7e9717cb3e`.

### Stock channel-list probe on hardware

[Capture](captures/lapis_wifi_stock_channels_probe_2026-12-03.txt).
All seven pre-scan capability checks matched. The stock 21-channel
list was present (count 0x15) and CID 0x03 TX completed. RX2
returned an event with ID 0x07, not a scan-completion event;
no 0x0d or beacons were recorded. The later CID 0x8a query also
completed TX but did not receive a matched reply. The 21-channel
list alone did not fix the failure. The original boot_a was
restored and hash-verified.

Do not repeat the channel-list test as a fix. For the next stock
comparison, classify masked address fields (zero, broadcast, or
specific) on-device without retaining actual addresses, and compare
the full command descriptor plus BSS/scan prerequisites. This
preserves privacy while checking assumptions in fields that the
previous masked comparison could not rule out.

### Stock scan TX header, address roles and BSS prerequisites

[Sanitized trace](captures/lapis_wifi_stock_scan_header_bss_2026-12-03.txt).
Both accepted directed requests had zero ordinary BSSID. For
the flags=0x02 request, random-MAC storage was also zero, the
same as the current shim; the flags=0x13 request had a specific
random MAC, consistent with random-MAC/random-sequence flags.
Actual addresses were classified in the phone's trace output
pipeline, never exported or saved in the computer capture.
SSID strings and network identities were not captured.

All 16 command-header words matched the shim after masking the
dynamic high-byte command sequence in DW9. This comparison is
at the stock TX descriptor builder, not an assertion about
every downstream write. The stock trace still shows two
pre-scan actions missing in the shim: the RRM capability
command CID 0x5a, and activation/deactivation of BSS 4 before
the first AIS scan. Its immediate AIS activation had the same
non-address fields as the shim (BSS 0, active 1, network 0,
own index 0, WTBL 5, link 0). None of the differences is a
proven prerequisite yet.

Next capture and isolate the exact stock 0x5a payload before
considering replay; do not combine it with the BSS 4 lifecycle
in the first comparison. No flash or reboot in this capture:
temporary hooks were removed, Android boot ID was unchanged,
background scan setting was restored, and Wi-Fi reconnected.

### Stock AIS RRM command isolated

[Capture](captures/lapis_wifi_stock_rrm_2026-12-03.txt). The installed
WLAN module hash matched the reference. A probe at the verified
`aisFsmInit` send call captured CID 0x5a, 44 bytes, for AIS BSS 0.
Version and enable were both 1. No unrelated command payloads
were read. Wi-Fi reconnected, background-scan preference was
restored, the trace hook was removed, and Android did not reboot.

The opt-in test sends the exact captured capability command after
Basic Config and before domain setup, as on the stock path. It
does not add a BSS 4 lifecycle or change the scan/21-channel
payload. It verifies TX and leaves the existing capability
checkpoints in place. The flag-off build matched the stock-channel
probe byte-for-byte. New image built and pack-verified, not flashed:
`artifacts/.xnu27-wifi-rrm-ab.Fm9bXQ/wifi-stock-rrm-probe.img`
SHA-256 `de984c5b3b4602ad78ce3389df26d1dca33912ba5e953f0d199ab198394e3775`.

### Stock RRM test on hardware

[Capture](captures/lapis_wifi_stock_rrm_probe_2026-12-03.txt).
CID 0x5a completed TX (0xc06c0000, DIDX 1). All seven pre-scan
capability queries matched, including after BSS activation.
The 21-channel scan completed TX but produced no SCAN_DONE or
beacons; the post-scan capability query also had no matched
reply. Stock RRM by itself did not fix the failure. Original
boot_a was restored and hash-verified.

Next isolate the observed temporary BSS 4 activation/deactivation
prior to AIS BSS 0. Compare its command fields and address
semantics on stock; keep the scan payload and other prerequisites
fixed so both changes are not attributed to one result.

### Temporary stock BSS 4 lifecycle isolated

[Address-class trace](captures/lapis_wifi_stock_bss4_lifecycle_2026-12-03.txt).
During Android startup two BSS 4 activation/deactivation pairs
preceded the first AIS BSS 0 activation. All four BSS 4 packets
used network type 1, own index 4, WTBL index 4 and link byte 0.
Activation used a locally administered unicast address distinct
from AIS; deactivation used zero. The first observed AIS
activation was global-unicast class; a later one was local.
Address comparison ran inside Android; no MAC bytes were exported
or retained. Wi-Fi reconnected, the background scan preference
was restored and temporary trace hooks were removed. Android did
not reboot.

The opt-in probe adds exactly two temporary BSS 4 on/off pairs
before AIS, using a synthetic distinct local address on activation
and zero on deactivation. AIS BSS 0 and the scan request are
unchanged. RRM and the other diagnostic checkpoints remain in the
baseline; flag-off Image matched the prior RRM build byte-for-byte.
Image built and pack-verified but not flashed:
`artifacts/.xnu27-wifi-bss4-ab.gJO6Ef/wifi-stock-bss4-probe.img`
SHA-256 `74980fd77a0e48930609115fed32df0a2aca15f0fe6992c41b77c591fb514ccf`.

### Temporary BSS 4 lifecycle on hardware

[Capture](captures/lapis_wifi_stock_bss4_probe_2026-12-03.txt).
Both on/off pairs completed TX. All seven pre-scan capability
queries matched, including after AIS BSS 0 activation. The
unchanged 21-channel scan completed TX; RX2 advanced by one
entry for event 0x07, not SCAN_DONE. No beacons or matched
post-scan capability reply were observed. The temporary BSS 4
pairs were not sufficient to fix scan. Android returned by
warm reset and the original boot_a was restored and verified.

Next compare how stock selects the AIS BSS 0 address and how the
shim interprets the firmware capability reply, retaining only
address classifications and equality checks. Do not treat the
different address class as a proven cause or change scan fields
without stronger evidence.

### AIS address selection comparison (no flash)

The locally saved OEM WLAN module matched the running Android
module by SHA-256. Its capability dispatch table maps tag 7 to
`nicCfgChipCapMacAddr`; the handler reads bytes 0–5 of the TLV
body and considers nonzero unicast valid. The shim uses the same
tag and offset. The earlier shim tag mask `0x7D777FF1` includes
tag 7, but a matched event does not guarantee a usable address.

The OEM driver can subsequently replace the embedded address
with a valid host-supplied address (configured override or host
NVRAM path), or generate one if neither source is valid. The
previous hardware test explicitly logged the shim's fallback to
its synthetic local address; the existing log cannot distinguish
all-zero, multicast, or a missing usable candidate in the final
pre-scan reply. The first stock AIS activation was globally
administered; a later activation was locally administered. No
source-selection message was found in the available Android
kernel log, so the active stock source remains unverified.

Next record each matched tag 7 candidate's presence, body length,
and validity class only. Then compare the OEM selected source
with the live stock AIS activation without exporting MAC bytes.
Do not change the scan request or flash based on address class
alone.

Checkpoint convention: make a local Git commit after each completed
experiment, with only relevant source and sanitized results. Keep
boot images, raw traces, identifiers and calibration data out of Git.

### Capability MAC classification probe prepared (not flashed)

The opt-in `LAPIS_WIFI_CAP_MAC_CLASS_PROBE` logs each validated
capability reply's sequence, tag 7 count, last tag 7 body length,
and one of missing, short, all-zero, multicast, local-unicast or
global-unicast. At AIS activation it also identifies whether the
existing logic chose the cached capability address or synthetic
fallback. If duplicates ever occur, a short last tag is reported
separately from the effective cache classification. The added
logs never output addresses or hashes. No changes to MAC selection,
BSS lifecycle, scan parameters, or RF configuration.

All classifier cases passed on the host. The flag-off Image
matched the tested BSS 4 build byte-for-byte. The new image was
pack-verified, including the embedded stock Android fallback:
`artifacts/.xnu27-wifi-mac-class.px2V9e/wifi-cap-mac-class-probe.img`
SHA-256 `204bdf905e7258b5362ebd7044724d04355e9b07608f0038446e5d990bb5fbde`.
The exact baseline defines are in the same artifact directory,
`baseline-flags.txt`. Hardware results are pending. Keep the
raw firmware console private; retain only the classified lines
and the existing scan outcome in the tracked capture.

### Capability MAC classification on hardware

[Capture](captures/lapis_wifi_mac_class_probe_2026-12-03.txt).
Each of eight matched capability replies (initial plus seven
checkpoints) contained exactly one tag 7 with an eight-byte body.
The six address bytes classified as all-zero at every stage,
including after NVRAM and BSS 0 activation. AIS therefore used
the synthetic fallback by design. This confirms it was not a
missing or short TLV, and that the NVRAM TX sequence did not
populate the firmware capability's address field in this run.

The scan TX completed but there was no SCAN_DONE, no beacon
and no matched post-scan capability reply. Android returned;
the original boot_a was restored and hash-verified. No address
bytes or firmware log payloads are in the tracked capture.

Next check the OEM's address source and whether its first stock
AIS activation uses that same address, with equality and class
reported on the phone. A missing usable embedded address in the
shim is established; whether it contributes to scan failure
remains unproven. Do not change the scan parameters as part of
the address-source comparison.

### OEM AIS address source verified on hardware

[Capture](captures/lapis_wifi_oem_address_source_2026-12-03.txt).
The installed driver matched the disassembled module by SHA-256.
In one successful Wi-Fi off/on cycle its capability handler received
an all-zero embedded address, the GLUE retrieval routine selected
the host NVRAM candidate (not the configured-override branch), and
the update routine accepted the host-supplied address. First AIS
BSS 0 activation used the same globally administered unicast
address as the selected adapter address. The second activation used
a different local unicast address. Comparison occurred entirely
on the phone; only classes and equality flags were exported.
Trace hooks were removed, the background-scan preference was
restored, wlan0 came back up, and Android did not reboot.

This establishes that the zero tag 7 is normal in stock too. The
actual difference is the host-provided address used for initial
AIS activation versus the shim's synthetic fallback. This does
not yet explain the scan failure. Next identify the exact host
NVRAM address field by a local equality check, not by assuming
the address offset in calibration frames, then isolate the AIS
address as the sole variable in a future test, keeping it private.

### Host NVRAM address field verified on hardware

[Capture](captures/lapis_wifi_oem_nvram_address_field_2026-12-03.txt).
The driver again chose the host NVRAM candidate after an all-zero
embedded capability response. The observed first AIS address matched
the selected adapter address. A sliding six-byte equality check on
the phone found exactly one match in the 6,146-byte stock WIFI
NVRAM record, at zero-based byte offset 4 (bytes 4–9 inclusive).
This verifies the field in the raw stock record on this device, not
an assumed offset in every transmitted calibration frame. The second
AIS activation used a different locally administered address as before.

Only classes, counts, offset and equality flags were exported.
Temporary probes were removed, the prior background scan preference
was restored, wlan0 returned up and the Android boot ID was unchanged.
No flash, new probe image or calibration modifications were made.
The next A/B should change only the first AIS BSS 0 activation
address, using the verified field without embedding or logging it
in tracked files, while retaining the same scan and RF settings.

### Host NVRAM AIS activation address A/B prepared (not flashed)

The existing private build calibration array has the same six-byte
field at offset 4 as the current phone's raw NVRAM record. Verified by
an equality check without exporting a fresh address or logging it.
`LAPIS_WIFI_HOST_AIS_MAC_PROBE` reuses that field, validates it as a
nonzero global unicast address, and changes only bytes 4–9 of the
first AIS BSS 0 activation command. An invalid field aborts to
Android. The synthetic BSS 4 pair addresses, scan request,
deactivation, calibration and RF inputs are unchanged. Diagnostics
log only the AIS source and class.

The flag-off Image matched the prior MAC classification build
byte-for-byte, and all private inputs were unchanged. The opt-in
image was pack-verified with stock Android fallback:
`artifacts/.xnu27-wifi-host-ais.TnFPgx/wifi-host-ais-probe.img`
SHA-256 `6dbe11fc0ef59836658ff7a6ee24ae7d74de09217e50a0a5cd37f7db60344c92`.
Exact baseline defines are in that directory's `baseline-flags.txt`.
Keep the image private: it contains the device's existing calibration
data. Hardware result is pending; no flash or reboot for preparation.

### Host NVRAM AIS activation address A/B on hardware

[Capture](captures/lapis_wifi_host_ais_probe_2026-12-03.txt).
AIS BSS 0 activated with the verified globally administered host
address. All seven pre-scan queries matched. TX completed for the
unchanged scan request, but no SCAN_DONE, beacon or matched
post-scan capability reply arrived. Using the stock address for
the first activation was not sufficient to fix the failure.
Android returned by warm reset and stock boot_a was restored and
hash-verified.

The OEM event dispatch table identifies the recurring RX2 event
0x07 as `nicEventSleepyNotify` (0x0d is `nicEventScanDone`).
The stock 0x07 handler consumes the byte at event offset 12 and
signals the HIF firmware-ownership path when it is nonzero.
These logs did not record that byte. Next trace the stock event
value and its placement relative to ownership and scan submission;
do not assume the pending event means the firmware was asleep or
change power behavior before collecting that evidence.

### Stock sleepy notification timing measured

[Capture](captures/lapis_wifi_stock_sleepy_scan_2026-12-03.txt).
Two ordinary Android scans completed 2,233 ms and 2,272 ms after
their CID 0x03 submissions. Both traces saw nonzero (1) notifications
before submission and after SCAN_DONE, but none between those
boundaries. Each notification triggered the HIF firmware-ownership
signal. In the run with ownership functions traced, the driver
requested ownership at submission and made no firmware-ownership
request until after completion; afterward the next notification,
signal and firmware-ownership request were consecutive. Ownership
function entries are requests, not new MMIO readbacks.

Thus 0x07 is also normal stock traffic outside an active scan.
The shim's pending 0x07 still has no decoded value or correlated
ownership state; its mere presence does not prove sleep or failure.
Next instrument its single state byte and sample the existing
ownership status register around scan submit/wait, without changing
power, scan or ownership behavior. Both stock runs left Wi-Fi up,
kept the Android boot ID and removed the temporary trace hooks.

### Sleepy event and owner readback diagnosis prepared (not flashed)

`LAPIS_WIFI_SLEEPY_SCAN_DIAG` logs only the validated RX2 event
0x07 state byte and an LPCTL readback when the descriptor is
consumed. Phase 0 is before CID 0x03 submission, 1 is during the
scan wait, and 2 is after it. Consumption phase is not the DMA
arrival time; use existing RX snapshots to identify a pending
descriptor. Up to eight events are printed, with a total count.

The same read-only ownership register is sampled before the
doorbell, immediately afterward, once per second during the
bounded wait, and at exit. Raw LPCTL and valid/unreadable
ownership classification are logged. No owner requests, RF
settings, AIS address or scan payload changes were added.
Host tests validated zero/nonzero state, packet type, event
ID and length bounds. Flag-off Image was byte-identical to the
tested host AIS build; the new image was pack-verified with the
stock Android fallback. Hardware measurement is pending:
`artifacts/.xnu27-wifi-sleepy-diag.DydcTm/wifi-sleepy-diag-probe.img`
SHA-256 `55076777f073fa7a2e8e6e4c654dd43a4df21d7dee257bd93d441e4a6ad56e67`.

### Sleepy event and ownership measurement on hardware

[Capture](captures/lapis_wifi_sleepy_diag_probe_2026-12-03.txt).
Both decoded 0x07 events had state 1; one was consumed before
scan submission and the other during the wait. LPCTL was 0
(host ownership) at both events and at all 12 scan samples
(before and immediately after the doorbell, seconds 1–9 and
at the 10-second exit). This rules out an observed handoff
to firmware during the test; it does not rule out an unsampled
transition or an internal firmware sleep state. Phase labels
are consumption, not proof of arrival timing; an already-set
RX IRQ before TX does not prove the next descriptor was done.

Scan TX completed, but no SCAN_DONE, beacons, or matched
post-scan capability reply arrived. Stock boot_a was restored
and hash-verified, Android completed boot and Wi-Fi reconnected.
Next compare the stock firmware-facing command timeline through
the first successful scan with the shim sequence, including
commands that change scan or channel-manager state. Preserve
regulatory parameters and avoid adding an ownership handoff
based solely on 0x07.

### Stock firmware-facing setup through the first successful scan

[Capture](captures/lapis_wifi_stock_command_order_2026-12-03.txt).
The installed stock driver hash matched the reference. Traced
only normal CONNAC command header fields at the WFDMA write
entry, not payloads, and the stock SCAN_DONE sequence. This
scope does not include ROM/init-format commands. The recorded
normal TX sequence 6–113 was contiguous: 95 entries before the
first CID 0x03, 12 more before its SCAN_DONE, which took 994 ms.
A WFDMA write entry is not by itself a command acknowledgment.
Android remained on the same boot, Wi-Fi reconnected, and the
temporary probes and preference changes were undone.

The shim has the initial debug, capability, Basic, RRM and two
domain commands, 23 NVRAM frames, one DBDC command and nine
power frames, a single later 0x70 feature pair, the BSS steps,
the scan and extra diagnostic queries. In this stock startup,
the first nine power frames came before DBDC, not after. Stock
also sent a second Basic Config, several 0x70 batches, extended
0xed/0x23, 0x93, additional domain and power packets, and
0x05/0x0a/0xc1 plus 0x10/0x4b/0x58 just before AIS activation.
Those differences are not individually proven prerequisites.

Disassembly maps observed matching-length call paths for 0x05
to power-save profile, 0x0a to packet filter, 0x10/0x4b to
address offload, 0x58 to FW suspend notification, and 0xc1
to multicast lists. The 0xca length alone does not distinguish
firmware time sync from chip config. Next identify the actual
0x05 call and its non-sensitive mode/BSS fields, and whether the
pre-scan 0x58 is a resume or suspend notification. Do not replay
whole batches, network-address payloads or alter RF/power limits
based only on command IDs and ordering.

### Stock power-profile and suspend/resume fields verified

[Capture](captures/lapis_wifi_stock_policy_fields_2026-12-03.txt).
The pinned stock module constructed a four-byte CID 0x05 power
profile for BSS 0: mode 2 and both reserved bytes zero.
The command entered WFDMA before AIS activation. This is normal
station power-save policy, not RF transmit-power settings.

The 68-byte CID 0x58 notification's first bytes are BSS index,
the suspend boolean forwarded by the stock caller, DTIM flag and
WoW flag. This boot of the Wi-Fi stack had two suspend notifications
(1, BSS 0 then BSS 1) before AIS activation and CID 0x03. Two
resume notifications (0, BSS 0 then BSS 1) followed the scan
submission by 36 and 39 ms at the WFDMA write entry. The DTIM
and WoW fields were zero in all four notifications. SCAN_DONE
followed scan submission by 1,093 ms. These are observed
ordering and values, not a requirement to suspend for scanning.

Only the four selected fields, normal command metadata and scan
completion were exported. The trace hooks were removed, Wi-Fi
reconnected, the preference was restored and Android did not reboot.
Next compare the same stock timing while the display remains
interactive, to distinguish a display-driven transition from
a scan prerequisite before deciding whether to isolate 0x05.
Do not replay both policies as one change.

### Stock power-policy timing with Android kept interactive

[Capture](captures/lapis_wifi_stock_interactive_policy_2026-12-03.txt).
Android was held Awake on USB and the power service confirmed
both Awake and stay-on at five points spanning Wi-Fi enable
and scan completion. The initial mode-2 CID 0x05 still targeted
BSS 0. Both CID 0x58 suspend notifications occurred before
CID 0x03 (30 and 24 ms before it for BSS 0 and 1 at WFDMA
entry), and both resumes followed 29 ms after submission.
SCAN_DONE arrived 1,109 ms after submission. As before,
DTIM and WoW were zero. No system wakefulness transition was
needed to see the pair; the observations still do not show
that the pair is required to scan or why the WLAN layer sends it.

Trace hooks were removed and both the background scan and USB
stay-awake settings were restored. Wi-Fi reconnected and the
boot ID did not change. The next isolated test can reproduce
only the four-byte CID 0x05 for BSS 0 (mode 2), after the
temporary BSS 4 commands and before AIS activation. Leave
CID 0x58, ownership, scan and regulatory settings unchanged.

### Isolated stock station power-save profile prepared (not flashed)

The opt-in `LAPIS_WIFI_STOCK_STA_PS_PROBE` adds exactly one
CID 0x05 with the four verified bytes (BSS 0, mode 2, two
zeros), after the two temporary BSS 4 pairs and before first
AIS activation. It waits for the TX completion bit and device
index before reuse, or returns to Android. Completion is not
a firmware acceptance event. Inserted slot shifts subsequent
transport sequences by one; the scan body is unchanged.
No suspend/resume notifications, RF limit, ownership or AIS
address changes were added. Existing sleepy readbacks are kept.

Flag-off Image matched the hardware-tested sleepy diagnostic
build byte-for-byte; both builds passed, all private inputs
matched, and the image was pack-verified with stock Android
fallback. Hardware run is pending:
`artifacts/.xnu27-wifi-stock-sta-ps.Il7Wyi/wifi-stock-sta-ps-probe.img`
SHA-256 `d0c9a4ecc1feea68bd35b7db7e97ba82d13119606d980440115c206502859c7e`.

### Isolated stock station power-save profile on hardware

[Capture](captures/lapis_wifi_stock_sta_ps_probe_2026-12-03.txt).
CID 0x05 mode 2 was submitted at sequence 0x36, and the TX
descriptor completed with DIDX 6. AIS activation and all seven
capability checkpoints matched the expected behavior. Host
ownership was observed at all 12 scan snapshots. The scan TX
completed as before, with no SCAN_DONE, beacon, or matched
post-scan capability reply. Mode 2 alone was not sufficient.
Original boot_a was restored and verified; Android completed boot.

Do not repeat mode 2 as a fix. Next isolate whether the stock
BSS 0 CID 0x58 pair matters, including how the second command
can be queued shortly after scan submission. Distinguish it from
BSS 1 and unrelated address-offload commands. Avoid replaying
network details, changing RF settings, or combining unrelated
unverified state changes.

### Isolated BSS 0 suspend/resume notifications prepared (not flashed)

`LAPIS_WIFI_STOCK_BSS0_NOTIFY_PROBE` adds two normal CID 0x58
commands to the tested mode-2 baseline: suspend for BSS 0 before
first AIS activation, then resume for BSS 0 targeted at 29 ms
after the unchanged CID 0x03 doorbell. The stock wrapper clears
all 68 payload bytes before populating BSS, suspend, DTIM and WoW;
on this path only suspend differs between the two packets.
Actual resume submission time is reported, since TX retirement
may delay it. Both notifications require descriptor retirement
and DIDX advancement, not an assumption of firmware acceptance.
If the expected ring slots cannot retire, the probe returns
to Android. The capability query moves past the reserved resume
slot. No BSS 1, address-offload, regulatory or RF changes.

Both builds passed and the flag-off Image matched the tested
mode-2 build byte-for-byte. Private inputs were unchanged.
The new image was pack-verified with stock Android fallback:
`artifacts/.xnu27-wifi-bss0-notify.yGQRdd/wifi-bss0-notify-probe.img`
SHA-256 `080ba84f4825e76db610b181a6a204d2daa1f8075e577a0a0c5125887e5f0d09`.
Hardware result is pending; no flash or reboot in preparation.

### Isolated BSS 0 suspend/resume notifications on hardware

[Capture](captures/lapis_wifi_bss0_notify_probe_2026-12-03.txt).
Suspend sequence 0x37 and resume sequence 0x3b both completed
TX (C0840000) and advanced DIDX as expected. Resume was
submitted 29 ms after scan submission. All seven pre-scan
capability checkpoints matched. Host ownership held at the
12 sampled times. The same single pre-scan sleepy notification
was decoded, and unlike the mode-2 baseline no second one was
processed during the wait. This is an observed difference, not
proof of an internal state change.

The scan TX completed, but there was no SCAN_DONE, no beacon and
no matched post-scan capability reply. The BSS 0 pair alone
did not unblock the scan. The original boot_a was restored and
verified, and Android completed boot.

Do not replay unrelated BSS 1 or network offload data without
evidence. Next compare the first and second stock CID 0x02
Basic Config payloads and the shim's existing Basic Config,
using field-level differences rather than adding a duplicate
or a full startup batch blindly.

### Stock Basic Config payload comparison

[Capture](captures/lapis_wifi_stock_basic_compare_2026-12-03.txt).
The first normal CID 0x02 was built by `wlanUpdateBasicConfig`
during adapter start. The second came from `wlanoidSetCSUMOffload`,
not the alternate start branch of the first function. Both
passed through WFDMA with 76-byte totals. Their entire 12-byte
payloads matched each other and the shim: LE32 words
0x00000000, 0x00070007, 0x00000000. The middle word consists
of two equal checksum-offload bitmasks. Stock scan completed;
Wi-Fi reconnected, the preference was restored, hooks removed,
and the Android boot was unchanged.

This rules out a Basic Config payload mismatch in the observed
startup, not a theoretical dependency on reissuing it later.
A duplicate with the same data is lower priority than an
unmatched setting. Next inspect the stock pre-scan CID 0x70
config groups for scan/channel-manager-related settings, using
only verified non-sensitive keys/values and preserving regulatory
and power-policy settings. Do not replay entire batches.

### Allowlisted stock feature comparison

[Capture](captures/lapis_wifi_stock_scan_cfg_allowlist_2026-12-03.txt).
Reused the existing hash-verified private capture of ten
`wlanFeatureToFw` normal CID 0x70 batches, with strict length
checks and an explicit numeric-key allowlist. No new phone
cycle, data export or flash was needed. `AdapScan` and
`DbdcMode`, the direct scan settings identified in these
batches, match the tested shim (both 0x0). The allowlisted
stock-only sends concern station bandwidth, PHY capabilities,
spatial streams and SMPS. Absence from the shim's 0x70 packet
does not establish a different effective firmware default.
Do not replay the entire feature batch or unrelated RF or
security settings.

A more direct difference remains in the first stock scan
request: 0x13 rather than the shim's 0x02. Inspection of the
pinned OEM `scnSendScanReqV2` shows that a valid scan-provided
address is copied to payload offset 0x45e and sets bits 0 and 4
in the flag byte at offset 6. The existing stock captures
already show a populated field for 0x13 and zero for 0x02.
A future isolated test can use the paired flags/address with
a synthetic local unicast address, preserving the verified
channel list, SSID length, calibration and RF settings. This
tests the first-scan path, not a conclusion that 0x02 is invalid.

### Stock first-scan flags/address comparison prepared (not flashed)

`LAPIS_WIFI_STOCK_FIRST_SCAN_ADDR_PROBE` mirrors the coupled flag
and address variant measured on Android's first successful scan.
It changes byte 6 from 0x02 to 0x13 and populates the six-byte
field at 0x45e with an independent synthetic local unicast address.
It does not reuse a phone, access point or existing network address.
The 21-channel list, synthetic SSID, BSS activation, channel domain,
transmit power and staged diagnostics are unchanged. Only the
resulting flags are logged, not the address.

The host byte-level test confirmed exactly the intended seven
payload bytes changed; flag-off Image matched the hardware-tested
BSS 0 notify build byte-for-byte, and private inputs matched.
The image was pack-verified with stock Android fallback:
`artifacts/.xnu27-wifi-first-scan-addr.7Mr3Gx/wifi-first-scan-addr-probe.img`
SHA-256 `af685c464706fcc4482977974a2a42129780d87e09ea25b95847242010f5b465`.
Hardware result pending; no flash or reboot during preparation.

### Stock first-scan flags/address comparison on hardware

[Capture](captures/lapis_wifi_first_scan_addr_probe_2026-12-03.txt).
The probe submitted the 21-channel scan with flags 0x13 and
synthetic local address. All seven pre-scan capability replies
matched. The BSS 0 resume remained at 29 ms; all 12 ownership
readbacks showed host ownership. The scan TX descriptor
completed but there was no SCAN_DONE, no beacon, and no
matched post-scan capability reply. The 0x13/address variant
alone did not unblock scanning. Stock boot_a was restored
and hash-verified, and Android completed boot.

Do not cycle through more scan payload guesses. The successful
TX descriptor establishes DMA progress but not execution by the
firmware scan engine. Next compare known-good stock and shim
command transport at the receive/dispatch boundary, looking
for existing indications of command consumption and response
routing. Keep the next evidence-gathering pass read-only and
do not flash another payload without an isolated hypothesis.

### Firmware-side scan marker correlated with stock success

[Capture](captures/lapis_wifi_scan_dispatch_comparison_2026-12-03.txt).
Without restarting or changing Android or its existing logger, a
normal scan entered WFDMA at 41 ms after the request marker and
SCAN_DONE was received at 2,214 ms. The same stock Wi-Fi logger
file and inode were held across both bounded windows. Its
two-second idle window contained no SCN Probe Req marker. The
seven-second scan-plus-tail window contained one. Only counts
were exported; this brackets the marker to the collection window,
not to a particular instant or raw command serial. Stock Wi-Fi
remained up and the temporary trace was removed.

The existing three stable and complete shim primary-ring captures
(mode 2, BSS 0 notify, and first-scan address) each contain the
SCIF transition but none contains the SCN Probe Req marker or
the sampled later TXM/NVRAM markers. Coupled with DMA TX done
and no matched SCAN_DONE, the last confirmed shim milestone is
command transfer, not scan execution. The missing firmware marker
does not by itself prove non-execution: Android's logger stream
and the shim's primary capture have different collection scope,
and the shim already stops showing some later initialization.

Next compare the stock logger's sources and consumption policy
against the shim's primary/MCU EMI metadata before adding another
payload test. Look for a scan-dispatch observable that the same
source produces on both sides; keep raw firmware messages private.

### Stock logger source and shim consumption comparison

[Capture](captures/lapis_wifi_stock_logger_source_2026-12-03.txt).
Both installed modules matched the local references. Disassembly:
`fw_log_wifi_read` selects the Wi-Fi main cache via
`connsys_log_read_to_user`; the MCU device uses a separate entry
and cache block. The worker copies segments and advances the
EMI reader modulo the ring size after each committed segment.
This is not how the shim snapshots the same memory: it never
advances the reader during the existing probe.

During a completed stock scan, the 128 KiB primary EMI block
committed 268,667 bytes into cache; twelve main device reads
returned exactly 268,667 bytes within the trace window. No MCU
reads or block-1 commits were observed. The existing Wi-Fi
logger file grew by 253,954 bytes in its scan window; file and
trace boundaries are not assumed identical. Crucially the logger
contained no SCN Probe Req marker in this successful scan.
Thus its presence is useful positive evidence in some scans,
but its absence does not diagnose failed execution.

In the existing shim capture, the primary ring held 21,082
bytes modulo capacity and both indices stayed unchanged across
the scan window; over 100 KiB of nominal capacity remained.
The distinct 32 KiB MCU ring stayed unchanged as well.
A full primary ring is not indicated at these snapshots.
Stock actively consumes the same primary ring, so next map
the stock firmware-log notification/CCIF status and IRQ handling
and gather read-only evidence before considering any cursor
write or notification ACK. No flash, reboot, Wi-Fi toggle
or logger setting change in this comparison.

### Stock CCIF log notification path measured

[Capture](captures/lapis_wifi_stock_ccif_log_notify_2026-12-03.txt).
The pinned stock driver reads chip status 0x7c03d010 and
passes the observed bitmask to its ACK write at 0x7c03d014.
The software interrupt handler calls the firmware logger when
bit 0 is set. During one successful stock scan, the trace saw
three bit-0 ACKs and three matching handler/worker IRQ entries,
with 188,405 primary log bytes committed to cache in the scan
window. It also saw bit-0 notifications in idle and after
completion. This is a log-ready notification, not scan
completion or proof that a particular command ran.

The stock map covers the chip address with the 0x7c000000
window at static offset zero. The runtime FDT Wi-Fi remap
index 1 selects the AP aperture at 0x18000000, yielding
0x1803d010 as the direct status candidate. This is a static
translation, not a verified live read from the shim. The shim
has not sampled this status; its existing IRQ counter is a
host-owned metadata field, not the CCIF register. A next
diagnostic should read the verified aperture/status only,
with no ACK or cursor write, and correlate bit 0 with primary
producer movement around scan. Stock remained connected; no
flash, reboot, or persistent setting change was made.

### Read-only CCIF log status diagnostic prepared (not flashed)

`LAPIS_WIFI_SCAN_CCIF_LOG_DIAG` checks the live Wi-Fi FDT
aperture and remap index before reading the statically mapped
0x1803d010 status candidate. If the mapping differs, only the
new diagnostic is skipped. The existing scan ownership
snapshots also sample CCIF status/bit 0 and the primary log
producer before the scan doorbell, just after it, during the
wait and at exit. Invalid readback sentinels are not classified
as an asserted bit. These reads are adjacent, not atomic. No
CCIF ACK, log-reader advance, register write, RF or scan-payload
change was added.

The FDT guard passed for the captured runtime tree and rejected
wrong remap index and truncated aperture while retaining baseline
DMA validation. Flag-off Image matched the hardware-tested
first-scan address build byte-for-byte, private inputs matched,
and the opt-in image was pack-verified with stock fallback:
`artifacts/.xnu27-wifi-ccif-log-diag.71QmOH/wifi-ccif-log-diag-probe.img`
SHA-256 `63c3853b35d3207fec654f712b03caf8238dcf9d204dcc5d48f1031443d74873`.
No live read or flash was performed during preparation.

### Read-only CCIF log status on hardware

[Capture](captures/lapis_wifi_ccif_log_diag_probe_2026-12-03.txt).
The live FDT aperture guard passed. The status readback at the
mapped CCIF address was 0x1 before scan TX, just after the
doorbell, at seconds 1–9, and after the 10-second wait. The
primary EMI producer was 0x6292 in all 12 paired snapshots.
Thus the log-ready bit was already set before the scan and
was set at every observed point, without observed producer
advance. Stock normally acknowledges this notification. These
samples do not prove that the pending bit blocks scan processing.

All seven capability checkpoints matched; the scan TX
descriptor completed, but SCAN_DONE, beacons and a matched
post-scan capability reply were absent. Original stock boot_a
was restored and verified; Android completed boot.

Next isolate a bounded acknowledgment of the verified log
bit alone against this read-only baseline, confirming whether
it clears and whether the producer advances afterward. Do not
touch the EMI reader or acknowledge other bits in the same test.

### Single CCIF log acknowledgment prepared (not flashed)

`LAPIS_WIFI_SCAN_CCIF_ACK_ONCE_PROBE` is a one-variable change
from the tested read-only CCIF build. After the pre-scan sample,
it checks the live Wi-Fi aperture again and qualifies only
status exactly 0x1, the observed stock bit-0 log notification.
It writes 0x1 to the adjacent mapped ACK register once, then
reads back status. It skips zero, mixed/other bits and invalid
readbacks. It never retries or advances the log cursor. The
scan, ownership and log producer measurements remain unchanged.

The host policy test mocked the register operations and verified
no reads/writes on an invalid aperture, no ACK for invalid or
mixed status, and a single write only to the expected ACK address.
Flag-off Image matched the prior hardware-tested read-only build
byte-for-byte. Private inputs were unchanged and the opt-in
image was pack-verified with original Android fallback:
`artifacts/.xnu27-wifi-ccif-ack-once.ZnUeRD/wifi-ccif-ack-once-probe.img`
SHA-256 `6ab6c10be6eda39597fe8b1b41f3e0b5dd9cd537a4c5ef5bd75810a196143e93`.
Preparation did not write to the phone; hardware result pending.

### Single CCIF log acknowledgment on hardware

[Capture](captures/lapis_wifi_ccif_ack_once_probe_2026-12-03.txt).
The single write changed CCIF status from 0x1 to 0x0. The
log-ready bit was clear in all eleven subsequent samples through
ten seconds, verifying the mapped ACK acts on the measured
status. There was no primary producer movement: all twelve
before/after samples read 0x95e4. This does not support a
pending CCIF bit as the blocker for the scan in this test.
No reader pointer change was part of the experiment.

All seven pre-scan capability checks matched, and scan TX
completed. No SCAN_DONE, beacon or matched post-scan reply
was seen. Original stock boot_a was restored and hash-verified,
and Android completed boot. Do not repeat ACKs as a scan fix
or add cursor writes based on this result. Next compare actual
WM liveness around scan dispatch with the no-scan control,
using existing verified readbacks and an unchanged scan body.

### Matched WM liveness scan and idle probes prepared (not flashed)

The paired WM diagnostic adds periodic reads of the existing WM PC
register (up to 500 observations, approximately every 20 ms) and
PC/monitor/ROM snapshots alongside the existing telemetry. Both
wait ten seconds, retain the same pre-scan setup and one verified
CCIF ACK, schedule the same BSS 0 resume after 29 ms, and end with
the same on-wire capability query. The idle build omits the CID
0x03 descriptor and compacts the physical TX slots after it while
preserving resume and post-window wire sequence numbers. A fixed
PC sample is not by itself proof of a firmware hang.

Both variants built and were pack-verified with stock Android
fallback. The non-instrumented build matched the previous
hardware-tested image byte-for-byte; private inputs match.
Hardware result is pending. Start with the idle control, then run
the scan variant after restoring stock between them.

- `artifacts/.xnu27-wifi-wm-liveness.dOu8gO/wifi-wm-liveness-idle.img`: SHA-256 `b7c927e643627710b0042927df693829271c95ae841270d13159ba65d067f0a3`.
- `artifacts/.xnu27-wifi-wm-liveness.dOu8gO/wifi-wm-liveness-scan.img`: SHA-256 `08ca9ce098ba6f26c367bfe17b80480f70e026fb8895c6c18a1074e03ac035a2`.

### WM liveness idle control on hardware

[Capture](captures/lapis_wifi_wm_liveness_idle_2026-12-03.txt).
All seven pre-window capability checks matched. No CID 0x03
descriptor was submitted. Over ten seconds, all 500 WM PC
samples were valid and 14 differed from the previous valid
sample, despite the one-second snapshots consistently reading
0x00901424. RX2 drained 29 entries. The post-window CID 0x8a
at sequence 0x3c returned the matched capability response
with 25 elements. No scan event is expected in the idle control.

Stock boot_a was restored and hash-verified, and Android
completed boot. Wi-Fi was enabled; association was not verified.
This is a working idle reference, not evidence that scanning works.
The next isolated comparison is the prepared scan variant.

### WM liveness scan attempt: no verified measurement

[Attempt record](captures/lapis_wifi_wm_liveness_scan_attempt_2026-12-03.txt).
The scan build installed and verified, but the handset showed a
black screen after reboot and Android ADB did not return on the
initial wait. After a manual restart, Android ADB returned.
Stock boot_a was restored and hash-verified; Android completed
boot and Wi-Fi was connected.

The expected scan marker was not found in the inspected pstore
capture. Neither entry to the probe nor scan dispatch can be
confirmed; there are no comparable WM samples from this attempt.
The idle reference remains valid. Verify test entry and a capture
channel that survives a manual reboot before repeating the scan.

### Independent USB entry witness prepared (no phone write)

A standalone Volume Down rehearsal uses the proven USB2 EP0
path to enumerate as `1209:0001` with product `Lapis Entry`.
It has no bulk endpoints, command channel or device serial
descriptor, runs no Wi-Fi code, and serves EP0 for at most
12 seconds. After restoring the USB controller it chains
into the embedded stock Android Image. The test ID is
shared and for this private experiment only.

Start `python3 tools/lapis_usb_entry_watch.py --port <physical-port>`
before reboot; get the port from wired ADB's `get-devpath`.
Wait for `ready` and redirect stdout to a private file on
the host. The watcher records state changes and only counts
the exact test ID plus product on that port. Its evidence
survives a phone restart independently of pstore. A missing
marker is not proof that the shim never entered: USB itself
might fail to enumerate. This witness does not capture
Wi-Fi telemetry or prove scan dispatch.

QEMU verified probe selection and pstore text, not USB
hardware. Host fixtures verified transient marker retention
and rejection of the old shared-ID product. Live stock
Android was not mistaken for the marker. The previous
ordinary USB and loader images are byte-identical with the
new flag off. The private image is pack-verified with the
original Android fallback. Run this rehearsal by itself
before integrating the witness in a matched Wi-Fi test.

- `artifacts/.xnu27-usb-entry.YiUoMx/usb-entry-rehearsal.img`
- SHA-256 `9c04a6b41c32a90363031b6c08dd9e31b367f62cd513f0cd54e881241e994bd7`

### Independent USB entry witness verified on hardware

[Rehearsal capture](captures/lapis_usb_entry_rehearsal_2026-12-03.txt).
The host saw the exact `Lapis Entry` witness on the expected USB
port for about 11.6 seconds. The phone log independently recorded
two bus resets, nine SETUP packets, completed configuration and
no forced VBUS. The USB controller state restored and the shim
chained into Android. Stock `boot_a` was restored and hash-verified;
Android completed boot and Wi-Fi was enabled.

No Wi-Fi probe ran. Next prepare a matched Wi-Fi pair with the
same entry witness before both runs; keep witness activity out
of the ten-second measurement window. A host entry observation
does not by itself prove either Wi-Fi initialization or scan
dispatch.

### Paired WM tests with a host USB entry witness (not flashed)

Both images run the same EP0-only `Lapis Entry` witness before
Wi-Fi. The firmware waits for a completed USB configuration and
returns from the witness after controller restoration. If no
configuration survives the 12-second window, it skips Wi-Fi and
chains into stock Android; a rollback failure uses the existing
recovery path instead of proceeding. The host watcher should be
armed on the same physical USB port before reboot. The host marker
proves probe entry; the pstore "starting Wi-Fi" line proves the
gate passed. Neither by itself proves scan dispatch.

With the new gate disabled, both rebuilt raw Images matched the
previous matched pair byte-for-byte. With it enabled, each
variant's Wi-Fi object still matched its original byte-for-byte.
QEMU exercised the no-configuration skip and both simulated
positive branches; it did not exercise USB or Wi-Fi hardware.
The standalone rehearsal image is unchanged. Both new images
were pack-verified with the original Android fallback at
0x1c00000. Start with the witnessed idle control on hardware;
compare to the witnessed scan only after verifying stock restore
and complete idle results.

- `artifacts/.xnu27-wifi-usb-entry.JavDeY/wifi-usb-entry-idle.img`: SHA-256 `86bc8e88a8d105ca0c80a31bf1e2a86167e996218741f3138ba9c2b137d38a97`.
- `artifacts/.xnu27-wifi-usb-entry.JavDeY/wifi-usb-entry-scan.img`: SHA-256 `049e1516dcba265cd45e1e0132d291f05579547bc26779d4c7baa34dd9c09ae4`.

### USB-witnessed WM idle control on hardware

[Capture](captures/lapis_wifi_usb_entry_idle_2026-12-03.txt).
The host saw the exact entry witness for about 11.6 seconds.
The phone recorded configuration without forced VBUS, restored
USB controller state, then entered the Wi-Fi idle path.

All seven setup queries matched. No CID 0x03 was submitted.
Over ten seconds the WM PC changed 14 times in 500 valid
samples and RX2 drained 29 entries. The post-window
capability reply matched with 25 elements. These counts
match the earlier unwitnessed idle control. Stock boot_a
was restored and hash-verified, Android completed boot,
and Wi-Fi was enabled.

This is the baseline for the prepared USB-witnessed scan
variant; do not infer scan activity or scan completion
from the USB witness alone.

### USB-witnessed WM scan attempt: entry confirmed, no measurement

[Attempt record](captures/lapis_wifi_usb_entry_scan_attempt_2026-12-03.txt).
The host detected `Lapis Entry` for about 11.6 seconds.
This proves the EP0 witness ran but not that the USB gate
passed, WFDMA started or CID 0x03 was submitted. A different
USB identity followed without ADB or fastboot, and the
owner saw a black screen. After Power-only recovery, ADB
returned; stock boot_a was restored and hash-verified,
Android completed boot, and Wi-Fi was connected.

There was no matching phone pstore marker after recovery.
No WM samples or scan result can be compared to the
witnessed idle baseline. Do not rerun the same full image
unchanged. Narrow the path with bounded, separately observable
checkpoints and a controlled Android return before the scan
doorbell; only then extend the observed interval to dispatch.

### USB-witnessed pre-scan reset checkpoint prepared (not flashed)

The opt-in checkpoint uses the witnessed scan build through BSS
activation, request-body preparation and the existing pre-submit
RX/IRQ/CCIF diagnostics. At the common WFDMA submission helper,
only CID 0x03 is intercepted, before its command header,
descriptor or TX doorbell is written. It records two explicit
pre-scan lines, issues a barrier, and warm-resets to the stock
Android fallback. Other commands are unaffected by the guard.
It does not start the ten-second wait, send a scan command, or
measure the scan response. A failure before the checkpoint can
still prevent a controlled warm reset.

The guard-off raw Image matched the previous witnessed scan
image byte-for-byte. A host mock of the common helper verified
that CID 0x03 reached reset without touching its packet, ring
or doorbell, and that CID 0x11 followed the ordinary submit path.
QEMU verified the test banner and simulated USB gate only.
The private phone image is pack-verified with the original
Android fallback at 0x1c00000. Confirm both the independent
USB marker and the exact pre-scan marker in Android pstore
before advancing to a dispatch checkpoint.

- `artifacts/.xnu27-wifi-prescan-stop.nSBVJB/wifi-prescan-stop.img`
- SHA-256 `66c797dfe6bc6f25f78cd8506fa21ecdcfdae4de443bfe71ce24be3b1be073e1`

### USB-witnessed pre-scan reset checkpoint on hardware

[Capture](captures/lapis_wifi_prescan_stop_2026-12-03.txt).
The host saw the entry witness for about 11.6 seconds.
Phone pstore confirmed USB configuration, USB rollback
and all seven startup capability checkpoints, including
the reply after BSS activation. The pre-submit stale IRQ
acknowledgment cleared the sampled status, and the single
CCIF ACK again changed status from 1 to 0.

The log reached the common CID 0x03 submit boundary and
explicitly recorded that it was not submitted, then preserved
the warm-reset marker. Stock boot_a was restored and
hash-verified; Android completed boot and Wi-Fi was enabled.
The pre-submit path succeeded in this run, but the result
does not show where the earlier full scan failed. The next
isolated comparison can submit exactly once and request the
same reset immediately, without any Wi-Fi status or RX reads
after the doorbell. Do not resume the full wait yet.

### USB-witnessed scan dispatch reset checkpoint

The follow-up uses the same witnessed scan setup and pre-submit
diagnostics. It records a pstore-only marker after preparing the
CID `0x03` descriptor, writes the TX15 doorbell once, and records
a second pstore-only marker once the write and its barrier return.
It then requests a warm reset without reading Wi-Fi status or RX.
The markers distinguish reaching the doorbell from returning from
the write. They cannot show firmware processing or a scan result.

A host mock verified the descriptor, single write and reset ordering.
The build with the checkpoint disabled matched the previous witnessed
scan image byte-for-byte. The dispatch image was pack-verified with
the existing Android fallback.

- `artifacts/.xnu27-wifi-dispatch-reset.igh0Zc/wifi-dispatch-reset.img`
- SHA-256 `9cb22b8e4a99c3dac7a49732d366ef810f853a5826cf1823b4cd3800b47d3fc7`

[Dispatch checkpoint on hardware](captures/lapis_wifi_dispatch_reset_2026-12-03.txt).
The host observed the USB entry witness for about 11.6 seconds.
Pstore recorded the setup checkpoints, both CID `0x03` markers
and the requested warm reset. Therefore the doorbell write and
its barrier returned before Android recovered. This run includes
neither TX descriptor polling nor RX polling. Stock `boot_a` was
restored and hash-verified.

### USB-witnessed scan TX descriptor checkpoint

The next matched image retains the dispatch checkpoint and polls
only the CID `0x03` TX descriptor in host DMA memory for up to 100 ms.
It logs the descriptor word and warm-resets before RX or Wi-Fi MMIO
status reads. A completed descriptor records DMA consumption and
does not establish firmware acceptance or scan completion. The
dispatch-only raw image remained byte-for-byte identical with this
option disabled.

- `artifacts/.xnu27-wifi-dispatch-tx.wKiYKL/wifi-dispatch-tx.img`
- SHA-256 `53cde9e275ec1cf3f4f27573e93faf855b3c011a17493638a4c30455399da715`

[TX descriptor checkpoint on hardware](captures/lapis_wifi_dispatch_tx_2026-12-03.txt).
The host observed the USB entry marker for about 11.6 seconds.
The matching pstore captured the returned doorbell write and
descriptor `0xc4e80000` (DDONE set, 1256 bytes). This proves DMA
completion for CID `0x03` in the same witnessed build that reached
the pre-scan boundary. The phone warm-reset and stock `boot_a`
was restored and hash-verified. The checkpoint did not sample
RX or observe scan completion.

Resume with a short, bounded RX descriptor-only window after TX
completion, preserving the known automatic reset. Keep Wi-Fi MMIO
and the original ten-second instrumentation outside that comparison.

### USB-witnessed three-second RX descriptor checkpoint

[Capture](captures/lapis_wifi_dispatch_rx_2026-12-03.txt).
CID `0x03` again completed DMA (`0xc4e80000`). No RX descriptors
were occupied at submission. In three seconds, RX2 slot 0 was
the only new completion. The 40-byte frame had event ID `0x07`
(SleepyNotify). No `SCAN_DONE` was observed. The monitor left RX
descriptors and Wi-Fi MMIO untouched. Android recovered and stock
`boot_a` was restored and hash-verified.

This checkpoint bypassed the normal post-scan BSS 0 resume path.
A matching follow-up adds the stock zeroed 68-byte CID `0x58`
resume using the common TX helper at about 29 ms, and checks
its DDONE in DMA memory. It then repeats the RX window without
recycling descriptors or reading Wi-Fi MMIO.

[BSS resume and RX checkpoint on hardware](captures/lapis_wifi_dispatch_resume_2026-12-03.txt).
The USB witness and all seven setup checkpoints matched. Scan
DMA completed (`0xc4e80000`), and the BSS 0 resume descriptor also
completed (`0xc0840000`). RX2 slot 0 was already occupied at scan
submission. No new RX descriptor completed in the following
three-second window. In the earlier scan without resume, the
same slot completed after the submission snapshot with
SleepyNotify. The timing difference prevents attributing that
notification to scan or resume. Neither run produced SCAN_DONE.
Both warm-reset, restored stock `boot_a` and verified its hash.
The RX-only build matched byte-for-byte with the new option off.

Observe WM liveness next on the now-recoverable scan-plus-resume
path. Start with a single verified PC register sample bracketed
by pstore markers, then compare against an otherwise matched
window without CID `0x03`. Keep the ten-second diagnostic path
out of this comparison.

- `artifacts/.xnu27-wifi-dispatch-resume.RuWBxS/wifi-dispatch-resume.img`
- SHA-256 `b7437af1aba8d3745b0b70866aaa2eb40c2d668d6fb87a93f142df7baf9db180`

### USB-witnessed WM PC read checkpoint

The next variant keeps the scan, BSS 0 resume and three-second
RX descriptor window. After that window it writes a pstore marker,
reads `WFSYS_PC_LOG` once, records the returned value, and warm-resets.
The previous resume image built byte-for-byte with this option off.
A single returned PC value tests register accessibility, while
liveness requires a comparison over time or against the idle path.

- `artifacts/.xnu27-wifi-dispatch-pc.zDRBXl/wifi-dispatch-pc.img`
- SHA-256 `8368d7dfb0bdd0556141422b9569d5807886ac975bd30780eed596894f681a92`

[WM PC checkpoint on hardware](captures/lapis_wifi_dispatch_pc_2026-12-03.txt).
The pre-submit PC was `0xf038cf5c`. The single read after scan
TX, BSS 0 resume and the RX window returned `0xf03848b6` without
blocking. RX2 showed one SleepyNotify with state 1, and no scan
completion. The changed PC establishes a transition across the
window; it does not show whether the PC continued changing.
The phone warm-reset and stock `boot_a` was restored and verified.

[Matched idle WM PC checkpoint](captures/lapis_wifi_dispatch_pc_idle_2026-12-03.txt).
The first launch showed neither the USB witness nor a matching
pstore banner, so it was excluded. The retry verified entry,
omitted CID `0x03`, and sent the same BSS 0 resume on the next
physical slot with the same wire sequence as the scan build.
It recorded PC `0x00901424` before the window and on the single
read after it. Six new RX2 frames appeared: two SleepyNotify
events and four `0x27` firmware debug events.

The scan run returned a different PC and one new RX event. It
did not produce the idle run's debug events or SCAN_DONE. Since
the starting PCs also differed, use repeated bounded PC samples
or correlated firmware log metadata before assigning a stall
location. Both verified runs warm-reset and stock `boot_a` was
restored and hash-checked.

### Matched three-second WM PC sampling

Both images run the same USB witness, WLAN setup and scheduled
BSS 0 resume. The scan build submits CID `0x03`. The idle control
skips it and retains the resume command's wire sequence number.
During the existing three-second RX descriptor window, each
variant takes up to 12 WM PC reads at nominal 250 ms intervals
with pstore markers around each read. A final read still follows
the RX report. The host does not recycle RX descriptors.
The single-read scan image rebuilt byte-for-byte with sampling off.

- Scan SHA-256 `f16a48e7a8fb58751aa50de9d3b0aa7bc9f7211dfaa31e3c2286db2f9d537147`
- Idle SHA-256 `54f319ee77e53544789c55fd6b71701db95c9a207035da427dd0147b9a0c5edc`

[Repeated PC samples with scan](captures/lapis_wifi_dispatch_pc_series_scan_2026-12-03.txt)
and [matched idle samples](captures/lapis_wifi_dispatch_pc_series_idle_2026-12-03.txt).
All 12 reads and the final sample returned in both USB-witnessed
runs. The scan run returned `0x00902886` first. From 250 ms
through the three-second exit, its PC values stayed within
`0xf03848b0–0xf03848c0` and varied within that range. No RX
descriptor completed after the submission snapshot. The idle
run returned `0xf038b41e` first, then `0x00901424` at every
remaining sample. Six new RX2 frames arrived in idle, including
four firmware debug events. Scan and resume TX completed,
both runs warm-reset, and stock `boot_a` was restored and verified.

The scan-specific PC range corresponds to offsets
`0x48b0–0x48c0` relative to the known WM EMI image base
`0xf0380000`. The on-disk Wi-Fi image matched the known CRC32
`0x18685c43`. The observations localize the sampled behavior
but do not identify the dependency that keeps WM in that range.
[Stock Android PC samples around a successful scan](captures/lapis_wifi_android_scan_pc_series_2026-12-03.txt).
Stock completed a 26-channel CID `0x03` scan in 2599 ms. The
read-only CONNSYS diagnostics sampled the same PC register
100 times around the request. None of the 28 samples during the
scan hit the shim's `0xf03848b0–0xf03848c0` range. The scan
samples included nine values, most often `0x00901424` (20 reads).
Transient visits to the shim range between stock reads remain
possible. The contrast is with the sustained sampled concentration
seen on the shim. No reboot or Wi-Fi toggle was used for the stock
comparison. The temporary tracing instance and probes were removed.

### Offline analysis of the WM loop after scan submission

GNU NDS32 disassembly of the Lapis WLAN firmware identifies the loop
seen in the shim scan run. The analyzed bytes start at file offset
`0x200` in `artifacts/.xnu27-wifi-firmware/wifi-a-prefix.bin`,
span `0x1741f8` bytes, and have CRC32 `0x18685c43`, matching the
device-side load check. The WM load address is `0xf0380000`.
The disassembler was built from [GNU Binutils](https://ftp.gnu.org/gnu/binutils/).
Prior [MediaTek WLAN firmware research](https://github.com/hauke/mtk-fw-re)
documents the NDS32 instruction set and mixed endianness.

```text
f03848a4  push25
f03848a6  sethi r1, 0xf068f
f03848aa  swi   r0, [r1 + 0xc1c]
f03848ae  movi  r0, 0
f03848b0  sethi r1, 0xf068f
f03848b4  sbi   r0, [r1 + 0xca8]
f03848b8  sethi r1, 0xf068f
f03848bc  sbi   r0, [r1 + 0xca9]
f03848c0  j8    0xf03848b0
```

The back edge is unconditional and covers the full range sampled
from 250 ms through the three-second shim scan window. WM keeps
zeroing two fixed bytes. At entry the routine saves its first
argument at WM `0xf068fc1c`. Its meaning and the immediate caller
remain unknown. The image contains a little-endian pointer to
`0xf03848a4` at image offset `0x3d76c` among other code pointers.
This gives a table reference for further analysis.

The next hardware comparison can read the saved word before CID
`0x03` and after the PC enters the loop, with the same reads in
the idle control. Applying the known CONNSYS EMI offset convention
gives candidate AP address `0x8648fc1c`. Validate its alias against
the board's EMI reservation and observed mapping before relying on
the value. Treat any new value as the entry argument until it can
be correlated with the caller or a decoded firmware report. No new
hardware test was run during this analysis.

A November 2026 bring-up report for another MT6878 phone also
reached NIC capability and reported a firmware domain-command
assertion with that project's command layouts. The report gives
another example of firmware reaching command processing on this
SoC. The Lapis loop has no confirmed link to that assertion.
[Lava Agni 3 MT6878 bring-up report](https://lore-kernel.gnuweeb.org/phone-devel/20261125200438.1586907-1-venkat.yadlapati@yahoo.com/).

### Phone-only WM entry-word probe

The matched variants read the candidate AP word at `0x8648fc1c`
at the CID `0x03` submission boundary and after the three-second RX
window and final PC sample. Both reads use the existing WFDMA path,
which first validates the CONNSYS EMI reservation and the MMU and
cache state. Each read has separate pstore markers before access and
after return. The address-to-WM alias and the meaning of the value
still require confirmation on hardware.

Volume Down selects the probe and Android is the default. The
phone-only variants omit the host USB witness. The existing USB scan
image reproduced byte-for-byte with the new option disabled.
The Termux bundle is `artifacts/lapis-wifi-wm-word-mobile.tar.gz`.
`start.sh scan` or `start.sh idle` checks the stock image, installs
the selected test image and reboots. `finish.sh` with the same mode
saves any matching pstore log to Download, then restores and verifies
stock `boot_a`. The host rehearsal uses a regular file as the boot
partition.

[Phone-only scan capture](captures/lapis_wifi_wm_word_scan_2026-12-03.txt).
Scan TX and BSS 0 resume both completed. WM entered the same
`0xf03848b0–0xf03848c0` loop by the 250 ms sample. RX2 delivered
one SleepyNotify and no SCAN_DONE. The candidate entry word read
zero at both checkpoints. The Termux readback verified stock
`boot_a` after the test.

WM startup code at `0xf03b9b20` copies the table beginning at
`0xf03bd58c` to `gp + 0x2e0`. This puts the pointer from
`0xf03bd76c` in slot `gp + 0x4c0`. An internal message
dispatcher branches on the message halfword at offset 2. Its
`0x14` branch loads that slot at `0xf03851c0`, sets `r0 = 0`,
and calls it at `0xf03851c6`, giving expected return address
`0xf03851c8`. The internal message ID has no confirmed link to
an AP command ID. Zero is consistent with this path and does
not establish that it ran or validate the AP alias.

The next Termux image takes the vendor N10 core register snapshot
when the final PC is in the loop. It saves and restores the host
debug selectors and logs each selector before reading its value.
The raw register dump can test the expected return address
without injecting a command into WM or modifying the firmware.
[MediaTek soc7_0 diagnostic implementation](https://github.com/riverqh/moto-6878_mediatek_kernel_modules_connectivity_wlan_core_gen4m/blob/lineage-23.0/chips/soc7_0/soc7_0.c#L2434).
The bundle is `artifacts/lapis-wifi-wm-caller-mobile.tar.gz`.

[Phone-only N10 snapshot](captures/lapis_wifi_wm_caller_scan_2026-12-03.txt).
The final live PC was `0xf03848be`. N10 selectors `0x1e`,
`0x22` and `0x25` gave `0x00901216`, `0x0090289e` and
`0x0090289e`, respectively. The selector settings and stock boot
partition were restored and verified.

WM boot copies firmware image offset `0x392e0` to runtime
`0x00900000`, up to `0x00903fcc` exclusive. In that mapping,
`0x00901216` is the link immediately after an indirect call in an
exception handler, before the context restoration sequence. The call
loads `gp + 0x36c`. The firmware table initializes that slot to
`0xf0382798`, matching N10 selector `0x02`. The target saves
the NDS32 exception registers EVA, IPC, ITYPE and MERR. The observed
link does not match the hypothesized internal message `0x14` call.
Both copies of `0x0090289e` are immediately after a read using the
RF-SPI register block at WM `0x7c042000`. The snapshot suggests an
exception in that area, with the cause and fault address still to
be confirmed from the explicit exception record.

The hardware-specific stock `conninfra.ko` lists Wi-Fi coredump
offset `0xb30000` in the MT6878 platform configuration. Its host
CSR conversion maps `0x7c042010` to `0x18042010`. The firmware
routines at `0xf03813e6–0xf03814ea` copy exception type, saved PC
and fault address to coredump offsets `0x80`, `0x84` and `0x88`.
The Termux exception build logs these slots, adjacent metadata and
the existing bus timeout latches before submission and after the
RX window. It reads the reserved dump region through the validated
CONNSYS EMI mapping. The next phone log can separate a fresh record
from cold-boot contents. The bundle is
`artifacts/lapis-wifi-wm-exception-mobile.tar.gz`.

The phone returned to Android and verified the stock boot partition.
The collection command found no `console-ramoops-0`. This leaves the
scan and exception record unverified for that boot. Android's boot
receiver can copy the previous kernel log to `SYSTEM_LAST_KMSG`.
[Android BootReceiver](https://android.googlesource.com/platform/frameworks/base/+/master/services/core/java/com/android/server/BootReceiver.java).

The screen variant keeps the scan checkpoint and reads only the
coredump state, ITYPE, IPC and EVA after the RX window. It displays
the live PC before the dump reads and leaves the values on screen
for 20 seconds before the same warm reset. It removes the added
pre-submit coredump reads and bus latch reads from the first
exception build. The Termux finish script looks for the matching
banner in pstore, `/proc/last_kmsg` and Android's DropBox log, then
restores and verifies the stock boot partition. If the Android log
is unavailable, the display provides the independent capture path.
The completed bundle is `artifacts/lapis-wifi-wm-screen-mobile.tar.gz`.

The screen build completed the RX window at live PC `0xf03848b8`.
The coredump state, ITYPE, IPC and EVA all read zero. Termux saved
the log and verified the stock partition after the probe. The EMI
header supplied no affirmative exception record in that run.

The current scan flags include the DDR sleep setting but omit the
previously verified `LAPIS_WIFI_RF_CLOCK_PROBE` settings. The
[phone-only caller capture](captures/lapis_wifi_wm_caller_scan_2026-12-03.txt)
and the [Android platform baseline](captures/lapis_wifi_android_platform_2026-12-02.txt)
show that the shim's LK handoff values differ from working Android:

| Register | LK handoff | Android |
| --- | --- | --- |
| `0x18003070` WLAN clock address | `0x0af40a04` | `0x0fff0a04` |
| `0x18003074` WLAN wake address | `0x00a00090` | `0x0fff0080` |
| `0x18041008` AFE digital enable | `0x00006600` | `0x00004400` |
| `0x1804100c` AFE digital top | `0x00000000` | `0x00068000` |
| `0x1804115c` AFE digital enable | `0x80000000` | `0x00000000` |

The Android RF-clock trial enables those five existing masked
settings on the screen build before WFSYS power-on. It uses the
same firmware, command sequence and RX window. The earlier RF-clock
trial was a ROM startup test, before the current firmware-ready
scan path was available. This test checks whether the Android
settings eliminate the terminal loop and yield a matched
SCAN_DONE. The package is
`artifacts/lapis-wifi-rf-android-mobile.tar.gz`.

[Android RF-clock settings on Lapis](captures/lapis_wifi_rf_android_scan_2026-12-03.txt).
All five requested fields read back at the Android values. Scan
TX and BSS 0 resume completed. The same terminal loop appeared
by 250 ms and no RX descriptor completed after the submission
snapshot. The EMI dump fields remained zero. Termux verified the
restored stock boot partition.

The stock `conninfra.ko` shows that first-user
`connsys_spi_master_cfg_mt6878` selects the MT6631 routine
`connsys_wt_slp_top_ctrl_adie6631_mt6878_gen`. Besides the two
clock/wake words already tested, it updates seven more words in
`0x18003078–0x18003090`. The module's MT6878 SPI operation table
also lists offset `0x10` as the command address register in the
first two entries of the RF-SPI block. Its value in working Android
and the additional seven top-control words have not been captured
in the previous platform baseline.

`tools/lapis_android_wifi_rf_baseline.sh` collects these registers,
the active peripheral mapping and A-die ID, and the vendor's saved
bus error registers while stock Android Wi-Fi is on. It makes only
register reads through the installed Android diagnostic interface
and needs no boot image change. A host rehearsal verified filtering
after the dmesg anchor and that unrelated register lines are excluded.

[Stock Android RF-SPI and bus capture](captures/lapis_wifi_rf_stock_2026-12-03.txt).
All 21 reads succeeded. Stock reported MT6631 ID `0x66318b01`,
the expected WLAN peripheral remap `0x1000`, and a readable RF-SPI
command address word at `0x18042010`. The latter is a live
transaction register. Its sampled value `0x1cac` is evidence of
readability only.

The MT6631 scan build includes the remaining seven settings from
the stock sleep-top routine at `0x18003078–0x18003090`. Each value
was checked against the capture using the vendor function's mask.
The probe logs the incoming values alongside the verified active
values, so the same run establishes whether the original shim
values differed. The scan, RX window and result screen use the
same sequence as the RF-clock-only trial. The package is
`artifacts/lapis-wifi-mt6631-spi-mobile.tar.gz`.

[MT6631 sleep-top profile on Lapis](captures/lapis_wifi_mt6631_spi_scan_2026-12-03.txt).
Six of the seven added fields differed at handoff. All seven read
back at the stock Android values after the probe applied them.
Scan and resume TX both completed, no new RX descriptor completed
in the window, and the final WM PC was `0xf03848b4`. The Wi-Fi
coredump header still read zero. Termux restored and verified the
stock boot partition.

The exception formatter's first destination for ITYPE, IPC and
EVA is WM SRAM `0x00402c80` through `0x00402c88`. The installed
WLAN module's `soc7_0_bus2chip_cr_mapping` maps those addresses
to AP `0x18482c80` through `0x18482c88`. The new build reads those
three words only after validating the WLAN FDT aperture. It also
reads the candidate alias for the exception handler's original
scratch at WM `0xf068ef84` through `0xf068ef8c`, where the
handler saves the first exception before calling the formatter.
The AP alias for this scratch has yet to be confirmed on hardware.
The screen and pstore show each source separately. The scan setup
matches the prior MT6631 test. The bundle is
`artifacts/lapis-wifi-wm-sram-mobile.tar.gz`.

Termux verified restoration of stock `boot_a` after the SRAM build
was installed. Collection found no matching banner in pstore,
`/proc/last_kmsg`, or Android's `SYSTEM_LAST_KMSG`. No screen
values accompanied the report. The boot result leaves the SRAM and
scratch accesses unverified. The display checkpoint before each
read group can distinguish a failure on a register load from a boot
that never reached the report.

The user subsequently reported that the display went black after
text appeared and that Power was needed to return to Android. The
last visible line was unavailable, so the failed stage within the
report remains unknown. The shared-memory build uses the MT6631
scan baseline and omits the direct WLAN SRAM access. After the
normal dump header it samples the candidate EMI aliases for the
first exception (`0x8648ef84–0x8648ef8c`) and nested exception
(`0x8648ef74–0x8648ef7c`). The second set lets a single run test
whether a fault inside the handler accounts for the empty main
record. The build displays the two sets separately and performs
the existing timed Android reboot. The package is
`artifacts/lapis-wifi-wm-shared-mobile.tar.gz`.

[Shared-memory exception capture on Lapis](captures/lapis_wifi_wm_shared_scan_2026-12-03.txt).
The probe completed and Android recovered the log. WM again ended
in the loop with no new RX completion. The header and both
candidate scratch copies read zero. Termux restored and verified
the stock partition. The reads did not recover a usable exception
record.

The same capture shows an A-die identity of `0x6b14f5bf` before
WFSYS setup. The previous MT6631 trial recorded `0x2e11f43f`.
Working Android repeatedly reports `0x66318b01`. WM boot calls
`0xf0385836` from `0xf0383288`. The function reads the shared
identity at WM `0x7c053800` and stores its two 16-bit fields in
its own state. This establishes a firmware consumer for the stock
identity value. The earlier SYSRAM experiment used that value
before WM startup worked and could not test a scan.

The identity comparison adds the captured MT6631 ID at AP
`0x18053800` through the existing verified platform setup,
before releasing WM reset. It keeps the previously tested
MT6631 clock and sleep-top fields and uses the proven ordinary
result screen. The bundle is
`artifacts/lapis-wifi-mt6631-id-mobile.tar.gz`.

[Stock MT6631 identity on Lapis](captures/lapis_wifi_mt6631_id_scan_2026-12-03.txt).
The identity register verified as `0x66318b01` before WM startup.
The phone log records both TX completions, the terminal loop at
the first 250 ms sample, no new RX completion, and a zero dump
header. The identity change did not resolve the scan in this run.

The installed module's `connsys_adie_top_ck_en_ctl_mt6878_gen`
uses CONNSYS resource index five, register offset `0x120`. The
runtime FDT identifies that resource as `0x18003000`. The module
sets bit 0 at `0x18003120` and waits for bit 1 to clear when it
needs the A-die clock enabled. This is separate from the RF-SPI
sleep-table clock and wake addresses already tested.

The next build adds that request to the identity run, records
the raw value before and after, and verifies both the enable bit
and completion of the clock transition before proceeding. It
keeps the request active through the same scan window. The
existing platform restore path handles early exits. The scan
checkpoint returns through the existing Android warm reset.
The package is `artifacts/lapis-wifi-adie-clock-mobile.tar.gz`.

[A-die top-clock comparison on Lapis](captures/lapis_wifi_adie_clock_scan_2026-12-03.txt).
The clock request was already enabled and its busy bit was clear
at the setup checkpoint (`0x11` before and after). Both TX
descriptors completed and the same WM loop returned with no new
RX completion. The experiment did not exercise an off-to-on
transition. The report still read zero.

The bus comparison keeps this baseline and samples the existing
vendor WFSYS AHB/APB and CONN2AP latches immediately before CID
`0x03` and on the visible post-window screen. It takes one WM
PC sample just before the CID `0x58` resume doorbell, retaining
the normal 29 ms target and logging the sample after the resume
submission. This can reveal a fresh bus address and establish
whether the terminal loop already existed before resume. The
package is `artifacts/lapis-wifi-wm-bus-stop-mobile.tar.gz`.

[Bus test stopped at preflight](captures/lapis_wifi_wm_bus_stop_preflight_2026-12-03.txt).
This boot reached the expected bus-test banner. CONNSYS power
control was `0x02000012`, with no power ACK, AP reset asserted,
isolation set and the bus clock off. The existing safety gate
skipped WFSYS register access and no scan or bus measurements
were taken. The preceding successful-entry capture had
`0xc200000d`, both power ACK bits and AP reset deasserted.
Retry the same image from a normal warm Android restart with
Wi-Fi enabled and confirm the handoff state in the next log.

The retry's Termux attachment mixed older DropBox exception
reports with the new test banner. It contained no matched bus
measurements. The retry photos independently show an active
CONNSYS handoff and a live WM PC of `0xf03848bc` on the result
screen. After the screen announced the bus latch reads, the host
took an ARM64 data abort at `FAR 0x184f0444`. The displayed
`ESR 0x96000010` decodes as a synchronous external read abort.
`ELR 0x40005104` maps to the load from that address in the
packaged shim's `log_wfsys_bus_status`. This is a host error in
the post-window diagnostic. The firmware had already entered
the loop before that host read.

The next variant uses the prior top-clock scan setup and omits
the post-scan BSS resume and the extra bus latch reads. It records
the repeated WM PC samples and RX window beginning after scan TX
completion. If it reaches the same loop, the BSS resume is not
required to reproduce it. The Termux collector accepts direct
records with the exact probe banner and measurements. If using
Android DropBox, it reads only the latest record and accepts
measurements only after that record's exact banner. The package
is `artifacts/lapis-wifi-no-resume-mobile.tar.gz`.

[No-resume scan on Lapis](captures/lapis_wifi_no_resume_scan_2026-12-03.txt).
CID `0x03` completed TX and the probe omitted BSS resume. The
first PC sample was `0xf038fdbe` in a firmware word-copy helper.
The 250 ms sample and the rest of the window stayed in the
terminal loop. RX2 produced one SleepyNotify and no SCAN_DONE.
This reproduces the loop without the resume command. Termux
verified restoration of stock boot.

The link-history probe keeps this scan baseline. Only when the
final PC is in the loop, it reads the host CSR link history via
the vendor GPR log selector. It records the head and 32 physical
slots and attempts to restore and verify both mux registers. The
next analysis can correlate valid historical link addresses with
the RF-SPI path and exception entry. It uses the host CSR aperture
used by the earlier successful N10 capture.
[MediaTek soc7_0 link log implementation](https://github.com/riverqh/moto-6878_mediatek_kernel_modules_connectivity_wlan_core_gen4m/blob/lineage-23.0/chips/soc7_0/soc7_0.c#L2399).
The package is `artifacts/lapis-wifi-wm-link-mobile.tar.gz`.
- k61 (2026-12-06, on boot_a after the user's OTA to OS4.0.11.0; dual images now built with LAPIS_STOCK=device/os4011_readback/boot.img): the big domain took LUT 0 (perf 0, 2600 MHz). The measuring thread never printed: it bound itself to cpu0, a small core hakios parks while the big ones have room, and never ran again -- the heat loop behind it with it. k62: measures cpu4 and cpu7 only.

### Consys PMIC supplies and clock buffer (2026-12-06)

The shim never turned on the supplies or the 26 MHz clock of the MT6631 A-die, which fits its A-die ID reading random
values (`0x6b14f5bf`, `0x2e11f43f`) where Android reads `0x66318b01`, and WM faulting at its first RF-SPI access
in the scan. hakios-mt6768's `redwood_connsys.c` turns on the XO_WCN clock buffer (step 2) and VCN18/VCN33 (step 3)
before CONNSYS.

[Android PMIC registers that follow Wi-Fi](captures/lapis_wifi_android_pmic_toggle_2026-12-06.txt): debugfs regmap
dumps with Wi-Fi on, off and on again; consys's rails are mt6363_vcn13 (1.3 V), mt6363_vrfio18 (1.8 V) and
mt6369_vcn33_1 (3.3 V); SPMI slaves 4 MT6363, 5 MT6369, 6 MT6319, 9 MT6685 (clock buffer). 15 registers are stable with
Wi-Fi on and change with it off.

[The same registers at the LK handoff](captures/lapis_wifi_pmic_handoff_2026-12-06.txt) (`LAPIS_WIFI_PMIC_READ`, read
only through PMIF SWINF channel 2): MT6369 `0xa414` and MT6319 `0x141c` at Android's Wi-Fi-off values, MT6363's
`0x1b44/0x1e10` (0x38) and `0x1e0e/0x1e0f` (0x24) at values of LK's own, the MT6685 clock buffer partly on (`0x1baa`
off, `0x0f9d` other).

`LAPIS_WIFI_PMIC_ENABLE` (`artifacts/.wifi-pmic-scan`, the wm-link scan flags without the link history, plus
PMIC read/enable; SHA-256 `c57eb34d...`): before WFSYS, each of the 11 non-counter registers gets only the bits that
differ between Android's on and off (on ^ off) set to the on value, read back and logged; then the same scan.
Built from the PC and installed over adb on boot_a (the dual image's Android half is boot_a after the OS4.0.11.0
update); Volume Down runs it, Power after the result returns to Android with the log in pstore.

[First PMIC-enable run](captures/lapis_wifi_pmic_scan_2026-12-06.txt): no write landed (every register read back unchanged; the data went to SWINF +0x10, Linux's WDATA_31_0 is ACC + 4), A-die ID still random (`0x2b119439`), the same WM loop at `0xf03848b4`, no SCAN_DONE; the phone returned to Android by itself after ~20 s. `wifi-pmic-scan2` writes the data at +0x04.

[Second PMIC-enable run](captures/lapis_wifi_pmic_scan2_2026-12-06.txt) (write data at +0x04, as tufs.c's working
spmi_write): still no register changed, the same loop at `0xf03848b8`, A-die ID random (`0x2e15b53d`). Those 15
registers are not controls: the stock regulator tables (mt6363-regulator.ko and mt6369-regulator.ko, pulled from the
vendor_boot ramdisk) give the consys rails' enables as MT6363 VCN13 `0x1d07` bit 0 (voltage `0x1b3f`), MT6363 VRFIO18
`0x1bcd` bit 0 (voltage `0x1f2c`), MT6369 VCN33_1 `0x1c3f` bit 0 (voltage `0x1db1`) -- the same with Wi-Fi on or off on
Android (0x01, 0x03, 0x03): Android keeps them on, so the toggle diff showed status and clock-buffer requests instead.
`wifi-pmic-read2` (read only) logs each enable and the seven bytes after it beside Android's values at the LK handoff.

[Consys rails at the LK handoff](captures/lapis_wifi_rail_handoff_2026-12-06.txt): MT6363 VCN13 `0x1d07..0x1d0e` all at
Android's values (on: it feeds the panel too), but **MT6363 VRFIO18 `0x1bcd` = 0 (Android 0x03) and MT6369 VCN33_1
`0x1c3f` = 0 (Android 0x03)**, with their control bytes `0x1bd1-0x1bd3` (Android 03 c0 03) and `0x1c43-0x1c45`
(Android 03 80 01) at 0 too. The A-die's 1.8 V and 3.3 V are off when the shim starts: its random ID and WM's fault at
the first RF-SPI access follow. `wifi-rail-scan` (`LAPIS_WIFI_RAIL_ENABLE`; SHA-256 `ba75840e...`): the voltages first
(VRFIO18 vsel `0x1f2c` = 0xc, VCN33_1 vsel `0x1db1` = 0xd, low nibbles, Android's), then the control bytes, then the
enables, 2 ms, read back; then the same MT6631 scan.

[Rails on, then the scan](captures/lapis_wifi_rail_scan_2026-12-06.txt): every write landed (VRFIO18 `0x1bcd` 00->03,
VCN33_1 `0x1c3f` 00->03, their control bytes to Android's values; MT6369 `0x1c43` read back 0x07, a status bit set by
the hardware once the rail ran). The scan still ended in the WM loop (`0xf03848bc`), no SCAN_DONE. The log's
`ADIE_CHIP_ID` is not read from the A-die: it is SYSRAM `0x18053800`, which conninfra fills after reading the A-die
over the top SPI; without conninfra it holds whatever the RAM powered up with, rails or not.

What is still missing is conninfra's A-die configuration, which runs before any radio on Android (stock
`conninfra.ko` from vendor_dlkm, symbols kept): `connsys_a_die_cfg_mt6878` (0x4d0 bytes) ->
`connsys_a_die_cfg_read_adie_id_mt6878_gen` (the real ID over the top SPI), the MT6631 `PART1`/`PART2` tables,
`connsys_a_die_efuse_read_*`, `connsys_a_die_thermal_cal_adie6631_conf`, `connsys_adie_clock_buffer_setting_mt6878_gen`,
`connsys_a_die_cfg_deassert_adie_reset`, `connsys_a_die_switch_to_conn_mode`; the SPI master protocol in
`consys_spi_read_nolock_int_mt6878` / `consys_spi_write_nolock_int_mt6878`. Next: disassemble these, read the A-die
ID over the top SPI from the shim first (read only), then replay the configuration.

### The A-die over the top SPI (from the stock conninfra.ko)

- SPI master `consys_spi_read_nolock_int_mt6878`: an 8-entry table (`.rodata+0x7198`, 32 bytes each: status offset,
  busy bit, address offset, read flag, write flag, write-data offset, read-data offset, mask) for SYS_SPI_WF1, WF, BT,
  FM, GPS, TOP, WF2, WF3. TOP (5): status `+0x00` bit 5, address `+0x50` (read `0xb000|addr`, write `0xa000|addr`),
  write data `+0x54`, read data `+0x58`, all 32 bits. Base `conn_reg_mt6878[14]` = `0x18042000` (entries are 24 bytes:
  vir, phy, size; RF-SPI at `+0x150`, top clock `[5]` at `+0x78`).
- `connsys_a_die_cfg_mt6878` order: GPIO mode (MT6637 only), A-die top clock `0x18003120` bit 0, reset released
  (`conn_reg[4]` = `0x18001000` + `0x10` bit 0), chip ID = top SPI `0x24` (upper half `0x6631`), then srclken (m10),
  efuse read, thermal data, `PART2`, conn mode, sleep-top control, top clock handling.
- `wifi-adie-id` (`LAPIS_WIFI_ADIE_ID_READ`, after the rails; SHA-256 `91dd66e2...`) logs the reset and clock words,
  releases the reset if held, reads top SPI `0x24` and says whether it is MT6631, then the same scan.

[First A-die ID read](captures/lapis_wifi_adie_id_2026-12-06.txt) (at the handoff, after the rails): the reset was held (`0x18001010` = 0x0a, 0x0b once released), top clock on (0x11), the SPI master idle, but top SPI `0x24` read 0. `wifi-adie-id2` reads it after the platform controls (the MT6631 sleep-top / SPI master fields), as conninfra's spi_master_cfg runs before a_die_cfg.

[Second A-die ID read](captures/lapis_wifi_adie_id2_2026-12-06.txt) (after the platform controls): reset 0x0a -> 0x0b,
SPI master idle, top SPI `0x24` still 0; scan still ends in the WM loop (PC `0xF03848BE`).

### What precedes Android's A-die ID read (stock boot log + conninfra.ko)

- Stock boot (`dmesg`, Wi-Fi on): `26M co-clock` (tcxo 0), `Consys HW version id(0x02050401)`, then
  `A-die chip id: 0x66318b01`, efuse `0xa00000a6, 0xa880a800`. The SPI protocol in the shim matches the stock table
  byte for byte (entry 5: status +0, busy bit 5, addr +0x50 | 0xb000, wdata +0x54, rdata +0x58).
- `consys` DT reg list (`/sys/bus/platform/devices/18000000.consys/of_node/reg`): index 19 = `0x18053800`,
  21 = `0x18070000` (HW semaphore), 22 = `0x1c001000` (SPM), 23 = `0x1c00a000`.
- `connsys_a_die_cfg_mt6878` first writes the co-clock type to `0x1805383c` (26M co-clock -> 1; Android reads 1),
  takes HW semaphore 12 (`0x18070000 + 0x2000 + 4*12`, a READ acquires it; release = write 1 to `+0x2200 + 4*12`).
- `consys_clock_buffer_ctrl_mt6878(on)` clears bit 3 of `0x10000504`.
- Clock source: `/sys/kernel/clkbuf` shows Wi-Fi/BT/GPS/MCU (SRCLKEN RC subsystems 6..9) mapped to MT6685
  XO-BBCK2/RFCK1A (voter 0x03c0), XO mode 1 = hardware (RC). RC at `0x1c00d000` (DT `srclken-rc@1c00d000`); per
  subsystem cfg `+0x20+4n`: bit 3 = software owns the request, bit 4 = FPM request (stock clkbuf.ko `rc_cfg`).
  Android: wf m08 `0x1c029c82`, mcu m09 `0x1c029c82`, bt m07 `0x1c029c92`.
- **Gotcha (2026-12-06):** reading the semaphore register through `/proc/driver/conninfra_dbg` on Android acquired
  it; Android Wi-Fi then failed and turned off, and re-enabling it ended in a kernel panic reboot. Never read
  `0x1807xxxx` semaphore registers on a live Android. Command `a <addr> <val>` = AP register write, `5 <addr> <mask>`
  = read (after `db9db9`).
- `wifi-rc` (`LAPIS_WIFI_RC_PROBE`, SHA-256 `f25d95f0...`): logs the RC against Android, writes the co-clock word,
  reads the A-die ID; if not MT6631, puts the RC Wi-Fi and MCU requests in software FPM, waits 5 ms, logs the RC and
  MT6685, and reads the ID again; then the same scan.

[wifi-rc result](captures/lapis_wifi_rc_2026-12-06.txt): the SRCLKEN RC config matches Android exactly at the
handoff; MCU (m09) status already full power (`0xC0208963`), Wi-Fi went to FPM after the software request
(`0xC0208962`), MT6685 `0x1b9a`=3. The A-die ID still reads 0 -> the 26 MHz clock request is not the cause. The
co-clock word `0x1805383c` is shared SYSRAM (garbage `0x6816072B` at the handoff; stock conninfra writes 1 before WM
boots, WM reads it). Next: walk `consys_hw_pwr_on` (conninfra.ko `0xed54`) step by step against the shim --
`consys_spi_clock_switch_mt6878`, d_die_cfg, `0x10000504` bit 3, A-die SPI pinmux/GPIO modes -- and check whether the
SPI busy bit ever sets after the address write (a gated master would never go busy).

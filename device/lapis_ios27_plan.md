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

The test image is
`artifacts/.xnu27-usb-loader/usb-loader-v5.img`, sha256
`0ef01cf51c4ffa7d751d8c59e383d6d16084e4edef7db9c45531af08dca0c6df`
(64 MiB; k61 payload `37cb34ac…`, Android fallback at `0x1c00000`).
Flash it to `boot_a`, hold Volume Down at the dual-boot line, then run
`tools/lapis_usb_echo.py --port 1-4 --stage <payload> --run` as root.
If the loader fails it prints the reason and returns to the dual probe's
"press Power = Android" prompt; restore the stock Slot A image with
`artifacts/.xnu27-usb-loader/write-boot-a.sh restore`.

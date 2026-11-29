# Lapis iOS-port status (updated 2026-11-29)

The phone dual-boots Android and iOS from `boot_b`. The stable iOS baseline
reaches the home screen with CPU rendering, touch input and speaker audio.
The Settings volume slider and both volume keys were verified with ringtones.

## Latest phone test

The v6 microphone probe completed both capture windows without cursor
faults. VUL9 wrote 217,126 words from the analog input and 107,610 during the
codec-tone phase. Every word was zero. The ringtone played afterward without
dropped frames or I2C errors in the log. The stable speaker boot image was
restored and verified over ADB.

- [v6 kernel build](https://github.com/oshahin89/lapis-device-tree-bootstrap/actions/runs/46133936697) at `ca90dae`
- [Bring-up notes](lapis_mic_bringup.md) and [v6 log excerpt](captures/lapis_mic_v6_2026-11-29.txt)
- Stable `boot_b` SHA-256: `ce46e0b6fa94ea277a511050395935e9d6d763d49019fed7cb3f6bb0fae61ca5`

## Earlier hardware milestones

| Milestone | Image | Evidence |
|---|---|---|
| Framebuffer measured: ARGB8888, buffer 0 `0xfd72f000`, stride 5120 | probe `a66e4e30…` | screen pattern |
| TOPRGU watchdog disable; Power + Vol-down still recovers | probe `e4c7d108…` | no resets for 2 min |
| LK → `tools/lapis_shim` → xnu 8796, up to `Waiting on <IOMedia Apple_HFS>` | `5bb385fd…` | screen (wrapped console) |
| Userspace PID 1 from a RAM disk (`rd=md0`, mockfs) | `393c3cd3…` | `init running as PID 1`, heartbeat |
| SMP: 4× A55 | `1d6cbc1f…` | `4/4 CPUs initialized` |
| SMP: 4× A55 + 4× A78 | `adc0d35d…` | `8/8 CPUs initialized` |
| HFS+ RAM-disk root (`SweetRoot`) | `468dc8fd…` | `hfs: mounted SweetRoot`, PID 1 |
| UFS host state read at LK's jump | probe `407f270d…` | IP_VER `0x10420200` = MT6878, refclk on, HCE = 0 |
| Return to fastboot without keys (reboot mode 3 + PSCI `SYSTEM_RESET`) | probe `2b06b551…` | back in fastboot after ~32 s |
| xnu panic → automatic return to fastboot (patch 0083, `lapispanicreboot=N`) | `04f5aae0…` | back in fastboot after ~59 s |
| NT38771 touch controller answers over bit-banged SPI3 | probe `b864fef0…` | chip ID `71 87 03` |
| iOS XNU kernel boots on HyperOS 4 (Android 17), RAM-disk root, PID 1 + heartbeat | `7a9b66be…` | `init running as PID 1`, `still alive` repeating (2026-11-16) |

See [dual boot](lapis_dual_boot.md) and [Android recovery](RESTORE_ANDROID.md) for the current image workflow.

## Subsystem status

| Area | State | Notes |
|---|---|---|
| UFS root | **works on iOS** | XNU mounts the read-write HFS+ `iosroot` partition. [UFS bring-up](lapis_ufs_bringup.md) |
| Touch + display | **works on iOS** (v13 touch, v14 full-screen 1.138× scaled display, 2026-11-22) | opt-in `lapisnt=1`; SPI3 controller driver; stages the flashless firmware and polls reports through SweetHID. GitHub Actions run 44506319609 built XNU with all 85 patches; details and limits in [lapis_touch_bringup.md](lapis_touch_bringup.md) |
| Battery + charging | **work on iOS** (v18, 2026-11-22) | bq28z610 gauge on I2C0, MT6375 charger on I2C5 (power-good, 1500 mA limits); [lapis_battery_bringup.md](lapis_battery_bringup.md) |
| Keys (power, volume) | **work on iOS** (v15, 2026-11-22) | Power/Vol+ from MT6363 TOPSTATUS 0x1e over PMIF ch 2, Vol− from GPIO 54; [lapis_keys_bringup.md](lapis_keys_bringup.md) |
| pstore log channel | partial | survives warm resets, lost on PSCI cold reset and on Power + Vol-down |
| Speaker audio | **works on iOS** | Persistent HAL playback and volume controls. [Audio bring-up](lapis_audio_bringup.md) |
| Microphone | silent capture | VUL9 DMA confirmed. Validate the codec tone independently before locating the break in the MTKAIF path. [Microphone bring-up](lapis_mic_bringup.md) |
| GPU and Metal | experiments paused | The stable boot uses CPU rendering. [GPU bring-up](lapis_gpu_plan.md) |
| USB, Wi-Fi/BT, modem, camera, sensors | open | |
| AMP scheduling (A78 as P cluster) | not started | all eight cores run as one SMP cluster |
| iOS userland | **reaches the home screen** | iPhone X iOS 16.7.16 userland on the UFS root. |

## Tools

| Tool | Purpose |
|---|---|
| `tools/lapis_xnu_patch_preflight.py` | strict patch-queue check |
| `.github/workflows/xnu-lapis.yml` | CI kernel build (macos-15, Xcode 16.0) |
| `tools/lapis_mkadt.py` | ADT (`--no-ufs`, `--with-a78`, `--debug`, `--qemu`, `--qemu-lapis-fb`, `--qemu-smp`) |
| `tools/ios-sweet/` | vendored MIT `mkpayload`, `mkinit`, `sweet-init.S`, `mkiosroot.sh`, `sweet-root-tweaks.py` |
| `tools/lapis_mkroot_hfs.sh` | HFS+ root image (sudo, hfsprogs) |
| `tools/lapis_shim/` | LK boot shim + probes (`build.sh OUT shim\|regdump\|pstest\|tchip`), `qemu_shim.py` |
| `tools/lapis_dual_image.sh` | **official**: payload → one boot_b with Android by default, iOS on Vol-up ([lapis_dual_boot.md](lapis_dual_boot.md)) |
| `tools/lapis_boot_pack.py` | pack into a boot_b copy (`--probe` / `--image --append [--android]`) |
| `tools/lapis_lz4.py` | LZ4 legacy codec for the stock kernel format |
| `tools/nt38771_fw_map.py` | parse the NT38771 firmware partition table |
| `tools/lapis_ipsw_extract.py` | pull DeviceTree + 3 dmgs from an iPhone X IPSW |
| `tools/lapis_gpt_plan.py` | plan an `iosroot` partition from a GPT dump (dry run) |
| `tools/lapis_qemu_regress.sh` | boot the kernel to PID 1 in QEMU and check milestones |
| `tools/lapis_payload/` | first-stage framebuffer probe and its QEMU check |

See [HANDOFF.md](../HANDOFF.md) for how to continue.

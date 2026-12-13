# iOS 27 cellular data and calls on Lapis

## Current evidence

The live Android snapshot supplied on 2026-12-11 is summarized in
[`captures/lapis_android_cellular_live_2026-12-11.txt`](captures/lapis_android_cellular_live_2026-12-11.txt).
It reports HyperOS `OS4.0.11.0.XPPMIXM`, a loaded SIM in slot 1, LTE,
registered Android radio services, running MTK radio/phone/IMS processes,
CCCI device nodes, and traffic on `ccmni2` (about 43.7 MB RX / 12.5 MB TX at
the sysfs snapshot). This strengthens the evidence that Android's modem data
path has carried traffic, but does not prove a current end-to-end data session.

Android's reference boot log (`captures/android_dmesg_cmdline_test_2026-11-22.txt`)
shows the MT6878 modem is brought up through the vendor CCCI stack:

- `ccci1` is the active modem instance (`CCCI_IOC_GET_MD_TYPE: 22`). The modem
  state moves from 0 to 2, then to 3 after CCIF SRAM receive work completes.
- The log shows the MD1 power-on path, CCCI port registration, DPMAIF setup,
  and modem-control nodes including `ccci_ipc_5`, `ccci_fs`, `ccci_ccb_ctrl`,
  and `ccci_rpc`.
- `ccmni1` and `ccmni2` open and receive packets. Their RX counters increase
  from 3/4 packets to 95 packets, with more than 42 KB received on `ccmni2`.
- Android starts `vendor.ril-daemon-mtk`; the radio services register data,
  voice, modem, network, SIM, and IMS interfaces for slots 1 and 2.

The hardware inventory (`captures/lapis_android_hw_baseline_2026-12-01.txt`)
also confirms the MT6878 CCIF blocks, CCCI driver binding, and `ccmni0` through
`ccmni20`. This is evidence that the stock Android modem and packet-data path
works. It is not yet a map of a safe iOS interface or a successful iOS modem
boot.

## Work order

### Runtime FDT map collected from the saved Android tree

`device/runtime_fdt.dtb` contains modem resources that are absent from the
small XNU platform description in `device/xnu27/lapis/`. The relevant nodes
are:

- CCCI CCIF at `0x10209000` and `0x1020a000` (each `0x1000`); SRAM size is
  `0x200`; interrupt specifiers are GIC SPI 228 and 229; six named infra
  clocks are listed (`infra-ccif-ap/md`, `infra-ccif1-ap/md`,
  `infra-ccif4-md`, `infra-ccif5-md`).
- DPMAIF at `0x10014000`, plus infra blocks `0x1022d000`, `0x1022c000`, and
  `0x1022e000`; interrupt specifiers are SPI 238 and 259. The FDT lists three
  clocks, bandwidth/OPP dependencies, and reset metadata.
- Modem control at `0x0d180000` with SPI 491 plus the two CCIF interrupts,
  power domain 0, and regulator references. This is a vendor control node,
  not a complete power-up recipe by itself.
- Fixed no-map shared-memory regions include AP/MD cache SMEM at
  `0x88000000` (`0x02560000`) and non-cache SMEM at `0x8c000000`
  (`0x00130000`). Modem-owned memory ranges are also declared around
  `0xd0000000`–`0xd7010000` and `0xed780000`–`0xee000000`.
- DPMAIF cache/non-cache pools are dynamically allocated from an allowed
  range; the FDT gives sizes (`0x190000`, `0x50000`) and alignment, not their
  final runtime addresses.

These are Android FDT facts, not yet values proven safe to map or program from
XNU. `tools/lapis27_mkadt.py` now places them in a root-level
`lapis-modem-inventory` ADT node for phone builds and omits it for QEMU builds;
no driver consumes the node. The XNU 27 patch helper also installs an explicitly
boot-arg-gated log routine (`lapismodem_inventory=1`) that prints the same
static resource map; it performs no MMIO, DMA, clock, IRQ, or SMEM operation.
`device/lapis_modem_map.json` supplies both the ADT fields and generated XNU
header, keeping their values in sync. The node and log are inventory only, not
a modem transport. Preserve every
modem and shared-memory reservation as unavailable to the XNU allocator. The
next useful Android capture should resolve the DPMAIF pool addresses and
IOMMU/DMA mapping, then capture the modem power sequence and clock/regulator
state. Do not start the modem or touch shared-memory contents before then.
The existing [`lapis_android_hw_baseline.sh`](../tools/lapis_android_hw_baseline.sh)
capture now includes the modem/DPMAIF/mddriver FDT resources, relevant reserved
memory properties, and per-interface `ccmni` counters for that follow-up run.

### 1. Record the live Android reference — initial snapshot captured

Capture, from the stock Android boot, the modem state and power configuration,
loaded CCCI/DPMAIF modules, CCCI character-device names, RIL and IMS processes,
registered radio services, SIM state, active `ccmni` interface, route, IP,
and a short packet-counter delta. Keep identifiers such as IMEI, IMSI, phone
number, and SIM authentication material out of saved logs.

The 2026-12-11 supplied snapshot captures radio services/processes, SIM/network
properties, device nodes, `ccmni` counters, and recent kernel modem logs. ADB is
not currently connected from this host. Route/IP details, a controlled
counter delta, resolved DPMAIF pool addresses, and live regulator/clock state
remain to be collected on a later Android session.

### 2. Bring up modem transport on iOS without transmitting

Map the live device tree and Android driver sequence for MD power, reset,
clocks, CCIF interrupts, DPMAIF, reserved memory/SMEM, and IOMMU. Compare those
with the saved MT6878 FDT/runtime maps. Port or implement only the minimum
transport needed to observe modem state and exchange a harmless readiness
query. Keep radio transmit disabled during this stage.

Do not treat the `ccmni` interface as an ordinary Ethernet device: the Android
driver uses vendor CCCI/DPMAIF descriptors and shared memory. First prove the
control path and memory ownership, then add packet queues.

### 3. Cellular data

After transport is stable, expose one packet-data interface in XNU. Establish
SIM/network registration and a data session through the modem control channel,
then verify IP configuration, DNS, route installation, and bidirectional
traffic with packet counters. Start with one `ccmni` bearer and one SIM. Do not
enable multiple bearers or dual-SIM routing until the single-bearer path is
repeatable.

### 4. Calls and messaging

After data works, map the control operations needed for SIM status, network
registration, dial, answer, hang-up, caller ID, and SMS. Voice needs a separate
audio route and codec/voice-call configuration. IMS/VoLTE also needs carrier
provisioning and the vendor IMS stack; registering Android's Radio HAL names
alone does not provide those services on iOS. First characterize what the
carrier exposes on this handset, then choose circuit-switched voice (if
available) or IMS integration.

## Current status and next action

- GPU work is paused; the CPU-rendered K243 build is separate from this work.
- No cellular driver or iOS RIL/IMS implementation has been added yet.
- The supplied live capture completes the initial radio-process, service,
  device-node, SIM/network-property, and interface-counter checks. Route, IP,
  active bearer/APN, and a controlled packet-counter delta were not captured.
- A static resource inventory is present in phone ADTs from
  `tools/lapis27_mkadt.py`, and XNU 27 prints it with
  `lapismodem_inventory=1`. The local K244 diagnostic image built and packed
  successfully; see
  [`ui-k244-modem-inventory`](experiments/ui-k244-modem-inventory/README.md).
  It has not been flashed. The K243 installer is checksum-pinned and rejects
  K244, so phone testing needs a separate install package with a K244-specific
  preflight. In parallel, a future ADB session can run the enhanced Android
  inventory script to resolve DPMAIF pool addresses and modem power/clock
  state. Keep iOS work observational and radio transmit disabled.

## 2026-12-13: Android capture and the driver source

- Capture: [`captures/lapis_android_modem_2026-12-13.txt`](captures/lapis_android_modem_2026-12-13.txt)
  (read-only: sysfs, device tree, `/sys/kernel/ccci`; no registers, no subscriber identifiers).
- **LK loads the modem image itself**: `/sys/kernel/ccci/lk_md` says `LK Load MD:[Enabled]`, `LK load MD success!`;
  `boot` = `md1:4`, `md_en=E`, image postfix `unlwctg_n`, CCCI driver V2, one modem. LK runs before our payload as
  well, so the modem image is probably already in modem memory when XNU starts (to be checked, without reading
  modem memory: the EMI MPU may protect it).
- DPMAIF pools are still dynamic: cache 0x190000 and non-cache 0x50000 (no-map), 4 KiB aligned, allocated in
  0x40000000..0xf0000000. The boot-time dmesg lines with their base were no longer in the ring buffer.
- Modem rails at capture time: MT6363 `vsram_modem` 0.80 V on, `vsram_digrf` 0.85 V on, `vsram_mdfe` off.
- Partitions: `modem_a`/`modem_b` (200 MiB, header `md1rom`), `nvram`, `nvdata`, `nvcfg`, `protect1/2`,
  `persist`, `proinfo`.
- Driver source: `reference/mt6878-device-modules` (mt6878-devs/android_kernel_device_modules, lineage-23.2, sparse:
  `drivers/misc/mediatek/eccci`, `ccmni`). The power-on (`fsm/md_sys1_platform.c md_cd_power_on`) is PMIC
  settings, topclkgen, srcclkena, flight mode by ATF, MD MTCMOS (pm_runtime), PLL; then `md_cd_let_md_go` asks ATF
  (`MTK_SIP_KERNEL_CCCI_CONTROL`, `MD_POWER_CONFIG`/`MD_KERNEL_BOOT_UP`). At probe the driver takes the power domain
  to "match lk on" and `md_start_platform` polls ATF `MD_CHECK_DONE` ("BROM PASS"). Much of the sequence is ATF
  calls, which stay resident under our boot too.
- Next (needs the user's OK): from XNU, ask ATF only the read-type questions (`MD_CHECK_DONE`, `MD_CHECK_FLAG`,
  boot status) to see what state LK leaves the modem in. No power, clock or memory change.
- k212 (2026-12-13, pushed to the phone, untested): my kernel tree (k211's) + `lapis_modem_state.c`
  (`lapismodem_state=1`): at 20 s and 40 s asks ATF `MD_CHECK_DONE`, `MD_CHECK_FLAG`, `MD_BOOT_STATUS` and logs
  `LAPIS MODEM STATE:` lines. CPU renderer (GPU off). apply.py adds it after the inventory step. Note: my
  ~/xnu27-local tree does not carry the inventory routine, only the state query.
- **k212 result (2026-12-13):** ATF answers the same at 20 s and 40 s: `MD_CHECK_DONE` a0=0 (BROM pass), flags 1/1/1/1,
  `MD_BOOT_STATUS` boot_ret 0, status_0 `0x544300F0`, status_1 `0x1d5`. mt6878 expects `0x544300F1` once booted. So
  LK loaded the image and the modem passed its boot ROM; it waits one step short of booted, very likely for the AP's
  `MD_KERNEL_BOOT_UP` ("set MD boot slave", `md_cd_let_md_go`). Android's first start does start_platform (BROM
  poll, then power off), power_on (PMIC, topclkgen, srcclkena, flight mode via ATF, MTCMOS, PLL), then let_md_go.
- Candidate next step (changes modem state: needs the user's OK): only `MD_KERNEL_BOOT_UP` on the modem as LK left
  it, then watch `MD_BOOT_STATUS` for 0x544300F1. Without Android's AP-side file server (ccci_fsd, NVRAM) the modem
  may stop or assert; radio should stay off without RIL commands, but that is not proven.
- k213 (2026-12-13, pushed, untested): `lapismodem_state=2`: at 20 s, only if the status is still 0x544300F0,
  `MD_KERNEL_BOOT_UP`; then `MD_BOOT_STATUS` each second for 60 s (`LAPIS MODEM BOOT:` lines).
- **k213 result:** `MD_KERNEL_BOOT_UP` answered ret 0, boot_slave 1, but the status stayed `0x544300F0`/`0x1d5`
  for 60 s: the call alone does not start the modem as LK leaves it.
- **Android's own sequence** ([`captures/lapis_android_ccci_boot_2026-12-13.txt`](captures/lapis_android_ccci_boot_2026-12-13.txt),
  from `/proc/ccci_dump`): at probe "dummy MD MTCMOS ON" (matches LK); at 8.0 s MTCMOS OFF, 4 ms, flight mode via
  ATF, topclkgen off (`md1_clk_mod = 0x300`); then PMIC voltages set to what they are (vmodem 0.80, vsram 0.80,
  vdigrf 0.70 V), topclkgen on (`md1_clk_mod = 0x0`), srcclkena and srclken_o1 bypassed, flight mode via ATF,
  MTCMOS ON, then boot slave (status 0/0 at that moment). ~200 ms later the modem asks for the AP runtime data
  (handshake over CCIF; runtime data at MD 0x4001e800, MPU non-cached 0x40000000+0x126000, cached 0x48000000+0x2560000).
- So the missing part is the power cycle: MD1 MTCMOS off/on (SPM), md1_clk_mod in topckgen, the ATF flight-mode
  call. Next: find those three for MT6878 in the source, then k214 repeats Android's cycle and the start call, and
  watches the status (the handshake that follows is not answered yet).
- k214 (2026-12-13, pushed, untested): `lapismodem_state=3`: Android's power cycle as the mt6878 sources do it
  (`mtk-scpsys-mt6878.c` "md" domain, scpsys_md_power_off/on; registers in `lapis_modem_state.c`), then
  `MD_KERNEL_BOOT_UP`, then the status every 100 ms for 60 s (`LAPIS MODEM POWER:` lines). Only if the status is
  F0 and the domain on, as k212/k213 saw.
- **k214 result (2026-12-13): THE MODEM BOOTS UNDER iOS.** The power cycle ran as written (MD_PWR_CON 0x4200000d ->
  0x2000009 off, ISO 0x3, bus protection acks set; then back to 0x4200000d, protections cleared; flight mode calls
  answered 0). Boot slave answered status 0/0 (as on Android), and 100 ms later `MD_BOOT_STATUS` = **0x544300F1**,
  status_1 0xee ("booted"), steady for 60 s. iOS kept running. The modem now waits for the CCIF handshake (it asks
  for the AP runtime data; on Android ~200 ms after boot slave). Nothing answers it yet.
- Next: the CCIF side, first only looking (which channel/message the modem raises), then the runtime data reply
  (Android's prepare_runtime_data: feature table at MD 0x4001e800, i.e. in the non-cached SMEM 0x8c000000).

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
- k215 (2026-12-13, pushed, untested): `lapismodem_state=4`: k214's boot (short status check), then the AP CCIF
  (0x10209000) watched read-only for 60 s: CCIF clock gates said (infracfg_ao CG1 sta 0x10001094, CCIF_AP bit 23,
  CCIF_MD bit 26, CCIF1 12/13) and turned on via 0x1000108c if off; RCHNUM/BUSY/START every 10 ms; channel SRAM
  (0x10209100, 512 B) dumped at the first RCHNUM and at the end. No ACK written. `LAPIS CCIF:` lines.
- **k215 result (2026-12-13): the modem's first message arrived.** Booted as k214 (F1 in 100 ms). AP CCIF read fine
  (clock gates not a problem). RCHNUM = 0x8000 (bit 15 = D2H_SRAM) already raised when the watch began: the modem
  wrote its runtime-data query into the CCIF SRAM (`struct ccif_sram_layout`): dl_header ffffffff 00000000 00000000
  5555ffff, then `md_query_ap_feature`: head "CCCI" (0x49434343) at +0x10, 64 one-byte feature entries
  (mostly 0x03, some 0x01, 0x02, 0x14), tail "CCCI" at +0x54. The rest of the SRAM (up_header + ap_rt_data, from
  +0x58) is stale, since we never answered. No reply -> at +33 s RCHNUM bit 16 (D2H_EXCEPTION_INIT), at +42 s bits
  17-18 (EXCEPTION_INIT_DONE, CLEARQ_DONE): the modem asserted on the handshake timeout, as expected; iOS ran on.
- Next: the reply. Android writes up_header + `ap_query_md_feature` (feature support, share_memory_support, AP/MD
  runtime data addr/size, MD MPU start/size) into the SRAM and rings H2D_SRAM, with each feature's runtime data in
  SMEM. Best reference: Android's own reply, read back on live Android (CCIF SRAM 0x10209158.., runtime data in
  the non-cached SMEM).
- **Android's reply, read 2026-12-13** (no live memory read needed: /proc/ccci_dump prints it), saved and decoded in
  `device/captures/lapis_android_ccci_runtime_data_2026-12-13.txt`. `ap_query_md_feature`: share_memory_support 2,
  AP runtime data MD 0x4001e800 (0x800), MD runtime data MD 0x4001f000 (0x800), MPU non-cached 0x40000000+0x126000,
  cached 0x48000000+0x2560000. The AP runtime data is 64 `ccci_runtime_feature` entries (0x370 bytes): boot info
  (0xf0000 start id), the SMEM regions (exception 0x40010000, CCIF 0x40043000, CCISM, CCB, DHL, netd, usb,
  audio, consys 0x48000000, usip, nvram cache 0x48d80000...), misc info (random seed, SBP id 0x79, CLIB time with
  timezone -120 min), MTU 0xdf0, and MD_MEM_AP_VIEW_INF (MD 0x0 = AP 0xd0000000, 0x40000000 = 0x8c000000,
  0x48000000 = 0x88000000). iOS's RAM starts at 0x140000000, so the SMEM (0x88000000, 0x8c000000) is free for this.
- k216 plan: after k214's boot, wait for RCHNUM bit 15, write the AP runtime data (Android's entries; fresh seed/time)
  at AP 0x8c01e800, write up_header + `ap_query_md_feature` into the CCIF SRAM after the modem's query, ack bit 15
  and ring H2D_SRAM (TCHNUM = 15), as md_ccif_send/ccci_md_prepare_runtime_data do; then watch for the modem's next
  messages (handshake 2 / exceptions) and its boot status. Read the exact SRAM offsets and the send path first.
- k216 (2026-12-13, pushed, untested): `lapismodem_state=5`: k214's boot, wait for the query (checks header
  0x5555ffff and both "CCCI" patterns), Android's AP runtime data into 0x8c01e800 (fresh seed + CLIB time), up_header
  + ap_query_md_feature_v2_1 into the CCIF SRAM, ACK 15, ring H2D_SRAM; 60 s watch (`LAPIS HS:` lines). Radio
  transmit: nothing here turns it on; the modem may do its own startup once the handshake passes.
- **k216 result (2026-12-13): the modem took the reply** (BUSY bit 15 cleared at once, i.e. the modem read it) but
  raised no data channel afterwards, and D2H_EXCEPTION_INIT (bit 16) came 15.7 s after the reply, then 17-18 at
  +24.9 s and bit 7 + 16-19 at +34 s. MD runtime data area (0x8c01f000) stayed zero. On Android the modem sends RPC
  requests (ccci_rpc_k: GPIO/ADC, md_eint) ~7 ms after the reply, then file-system (NVRAM) traffic: those go through
  the CCIF ring buffers in SMEM (MD 0x40043000 = AP 0x8c043000), which Android initialises (md_ccif_ring_buf_init,
  ccif_start's SRAM/queue reset) and iOS has not. Likely cause, unconfirmed.
- k217 (pushed, untested): `lapismodem_state=6`: k216 plus the exception area (AP 0x8c010000, 64 KB) read 5 s after
  the exception and at the end (`LAPIS EXREC:`; first 0x40 bytes of each page, printable strings, long digit runs masked).
- **k217 result (2026-12-13): the modem's own crash record**: "[EX Early Stage] Assert fail:
  mcu/driver/ccismcore/src/ccismcore_ccci.c 1373 0x15f0" (modem build MOLY.NR17.R1.MP5.TC8.PR2.SP.V5.P55). ccismcore is
  the modem's side of the CCIF ring buffers; the runtime data points it at MD 0x40043000, size 0xb4280, which is
  exactly Android's 16 gen98+ queues (40-byte control + rx + tx each), and at 0x400f7400 for the exception rings
  (0x1e280 used of 0x1e400). Android formats both at probe (ccci_create_ringbuf: 0xEE0000EE x2, rx/tx read/write/
  length, 0xFF0000FF x2); iOS never did.
- k218 (pushed, untested): `lapismodem_state=7`: both ring areas formatted and the CCIF SRAM zeroed just before the
  start call, then k217's handshake and reads; each data queue raised gets its rx ring said (`LAPIS RING:`).
- **k218 result (2026-12-13): rings fixed, the modem moved on.** Both ring areas formatted (q0 0xEE0000EE x2,
  rx length 0x14000; exception rings 0x1e280 of 0x1e400). Handshake as k216, then 10 ms after the reply the modem
  wrote 0x1d8 bytes into **queue 1's rx ring** and rang channel 1: pkg header 0xAABBAABB, length 0x1c8, then a
  ccci_header (data0 0, data1 0x1c8 ...). Queue 1 is CCCI_RPC_RX (port_cfg.c), matching Android, where the first
  thing after the reply is ccci_rpc_k (IPC_RPC_GET_GPIO_ADC_OP, md_eint queries) ~7 ms later. Nobody read it, and
  34 s later a new, later assert: ccismcore_ccci.c **2062** (0x1 0xa00b6a0 0x1), i.e. no longer the ring check
  (1373). Then the usual exception channels and bit 7/0/1 at +52 s.
- Next: read the RPC request(s) (rpc_pkt: op id + parameters; Android's port_rpc.c ccci_rpc_work_helper), answer
  them with Android's values (its ccci_dump shows GPIO/ADC request 3, md_eint src-pin/interrupts/dedicated/debounce/
  sockettype), and see what comes next (on Android: NVRAM file-system traffic, queue 4 CCCI_FS, served by ccci_fsd).
- k219 (2026-12-13, pushed, untested): `lapismodem_state=8`: k218, then for 60 s each raised data queue is read
  (ACK, 0xAABBAABB/0xCCDDEEFF framing, read pointer moved) and said (`LAPIS RX:`); RPC requests answered on queue 1
  (`LAPIS RPC:`): GET_GPIO_ADC -> ret 0 + "pin not found" output, GET_EINT_ATTR -> Android's SIM1 DT values (SIM2
  error), others FS_NO_OP. Other channels (e.g. FS on queue 4) only said, not answered.
- **k219 result (2026-12-13): first RPC answered and taken.** q1 456 bytes, ch 32 (RPC_RX) seq 0: GET_GPIO_ADC v2,
  reqMask 3, pins GPIO_FDD_Band_Support_Detection_1..4. Reply (124 bytes, ret 0, all "not found") sent; the modem
  went on to RF init and asserted in `mcu/l1/mml1/mml1_rf/src/mmrf/gen99/mml1_rf_error_check.c` 211 (0x1 0xf),
  i.e. no RF board variant. Android's DT (gpio_usage_mapping) maps those pins to GPIO 190..193; Android reads them as
  0, 0, 1, 0 (debugfs pinctrl `pins`, capture `lapis_android_md_band_gpio_2026-12-13.txt`).
- k220 (pushed, untested): `lapismodem_state=9`: k219 with those four pins answered (pin numbers 190..193, values
  0,0,1,0).
- **k220 result (2026-12-13): RF check passed.** Band pins answered (190..193 = 0,0,1,0); next RPC seq 1 was 0x4014
  IPC_RPC_AMMS_DRDI_CONTROL (188-byte param), answered FS_NO_OP -> assert `dsmgr/src/dmmgr_amms_v2.c` 579
  (0xfffffc17). Android serves it in userspace (vendor `ccci_rpcd`, not committed; disassembled): request [0] cmd
  (1 INIT, 2 COPY), [1] seq, [4] version 3 (INIT) / last flag (COPY), [5] set count <= 15; INIT (start,size) pairs
  at +8; COPY (src,dst,len) triples at +8: `md1drdi`[src..] -> DRDI SMEM (MD 0x40116000 = AP 0x8c116000, 64 KB)
  [dst..]. Reply ret + 8 bytes ([0] status 0/0xff/0xfe, [1] seq, [4] 3). `md1drdi` = modem_a partition section at
  0x3505900 (+0x200 header), 0x819460 bytes (partition read to scratch only; firmware stays off git).
- k221 (pushed, untested): `lapismodem_state=10`: INIT answered as ccci_rpcd does; COPY ranges logged and answered
  "copy fail" (`LAPIS AMMS:`). k222 will carry exactly those md1drdi bytes.
- **k221 result:** INIT (9 sets) accepted; COPY seq 2 asked set 6 (md1drdi+0xc9960 -> DRDI+0, 0x10000, not last);
  "copy fail" -> assert dmmgr_amms_v2.c 303 0xff (as expected).
- k222 (pushed, untested): `lapismodem_state=11`: COPY served by reading md1drdi from UFS (ufshc_read, READ only,
  LUN 2 byte 1392640*4096 + 0x3505b00 + src) into the DRDI SMEM. Expected first words of set 6:
  `0000ffff 00004e20 0000000a 000f0041`.
- **k222 result:** 28 COPY requests (sets 6,7,8,5 in 64 KB pieces, then 0..4 with last=1) all answered, but from the
  wrong UFS offset (sysfs `start` is in 512-byte sectors: modem_a = LUN 2 byte 0x2a800000, not *4096). Modem then
  asserted `digrf_platform/md99/src/digrf_iomux.c` 763.
- k223 (pushed, untested): `lapismodem_state=12`: right offset + md1drdi header check before the first copy.
  Expected set 6 first words: `0000ffff 00004e20 0000000a 000f0041`.
- **k223 result (2026-12-13): RF data right, RF init passed.** md1drdi header ok, set 6 = `0000ffff 00004e20 ...`;
  26 GET_EINT_ATTR RPCs answered (SIM1 hot plug ok, others -11); then the first **NVRAM FS** request (q4, ch 14,
  `X:\nv_config...`), unanswered -> assert ccismcore_ccci.c 2066 0x4 at ~34 s. Android: md_fsd v2.3 inside
  `ccci_mdinit` (disassembled locally, not committed): ops 0x1001 OPEN .. 0x1026 (list in lapis_modem_state.c);
  data from /mnt/vendor/nvdata/md + protect_f/md + protect_s/md (~17 MB, 479 files, incl. CALIBRAT and NVD_IMEI).
- k224 (pushed, untested): `lapismodem_state=13`: FS requests logged (`LAPIS FS:` op, args, UTF-16 paths) and
  answered -9 (not found) as a probe. Open question for the user: where iOS gets the NVRAM files (snapshot into the
  image vs read-only ext4 from UFS); writes stay in RAM either way.
- **k224 result:** reply format accepted (op, argc 1, [4][-9]); 25 FS requests: OPEN X:\nv_config (flags 0x500),
  many 0x1024 CMPT_WRITE appends to Z:\nv_boot_trace and X:\nv_mini_dump (modem's own logs), 0x1021 on
  Z:\NVRAM\NVD_IMEI\NV01_000, OPEN Z:\FAT99244B9C.log, OPEN Z:\NVRAM (dir) -> not found -> assert
  `mcu/service/nvram/src/dev_access/dev_fs.c` 234 0x101 0xffffffff. Real files needed next.
- k225 (pushed, untested; user chose "read from UFS"): `lapismodem_state=14`: NVRAM FS served by
  `device/xnu27-patches/lapis_touch/lapis_nvfs.h` (read-only ext4 over ufshc_read, LUN 2; Z=nvdata/md
  X=protect_f/md Y=protect_s/md W=nvdata/md_cmn; 16-block cache; writes and created files in RAM only).
  PC check against partition copies (deleted after): 397/397 Z files + 40/40 X files byte-identical to Android's
  sha256; FIND lists NVD_DATA (249 entries). Ops served: OPEN SEEK READ WRITE CLOSE CLOSEALL CREATEDIR DELETE
  GETFILESIZE GETATTRIBUTES FINDFIRST/NEXT/CLOSE; others (CMPT_READ/WRITE, 0x1021, ...) still -9 + logged.
- **k225 result:** volumes mounted (md inode 12 x3, md_cmn 179); OPEN Z:\NVRAM (0x900) -> handle 1; FAT log created
  in RAM (0x20400); but op 0x1021 = RESTORE (md_fsd -> libnvram NVM_RestoreFromBinRegion_OneFile) on
  Z:\NVRAM\NVD_IMEI\NV01_000 answered -9 -> assert dev_fs.c 234 0x101 again.
- k226 (pushed, untested): `lapismodem_state=15`: RESTORE answered 0 when the file exists (nothing written).
- **k226 result:** RESTORE answered 0, same assert dev_fs.c 234; still no NVRAM file read. Suspect: CMPT_WRITE
  answered with 1 arg where md_fsd sends 3.
- k227 (pushed, untested): `lapismodem_state=16`: CMPT_WRITE/CMPT_READ served as md_fsd (struct + reply layout from
  its code, see lapis_modem_state.c); writes in RAM.
- **k227 result:** CMPT replies taken, but all 19 CMPT_WRITEs failed -18 in the RAM overlay (fixed 512 KB alloc) and
  each opened a new handle (bits 0x25 leave it open). Same assert.
- k228 (pushed, untested): `lapismodem_state=17`: overlays sized to the file and grown (cap 4 MB; nv_boot_trace is
  already 1.4 MB on disk), 64 handles with the oldest recycled, failed CMPT closes its handle. PC test: 200 appends
  to nv_boot_trace ok.
- **k228 result:** all FS requests succeed (writes in RAM), same assert dev_fs.c 234. Android's nv_boot_trace (the
  modem's own FS log; read on the phone, scratch copy deleted) shows identical requests up to RESTORE, then
  `Z:\FACTORY99244B9C.log`, `Z:\NVRAM\NVD_DATA\` and CMPT_READs (BITMAP, NV0S_000, NV01_000, X:\MC*, MOVE to Y:);
  under iOS it asks `Z:\FAT99244B9C.log` and `Z:\NVRAM`. Names = modem raw-entity table (BITMAP FAT FILELIST ...
  FACTORY, addr_info_raw.c "%s%s%02X%02X%02X%02X.log"). Suspect: NVRAM cache SMEM (feature 36, AP 0x88d80000,
  0x1727c0) holds stale Android data after the warm reboot.
- k229 (pushed, untested): `lapismodem_state=18`: that region logged (nonzero count) and zeroed before the start call.
- **k229 result:** NVRAM cache held 55386 nonzero words (header `ffffffff ffff0000 48d80240 48ef27c0 00172580`);
  zeroing it changed nothing (still FAT path, same assert).
- k230 (pushed, untested): `lapismodem_state=19`: the modem's own log text from its CMPT_WRITEs printed as
  `LAPIS MDLOG Z:/X:` lines (6+ digit runs masked).
- **k230 result (key):** the modem's own log shows every FS reply taken as **-1001** after ~11000 ticks (Android
  OPEN ~960), incl. ones we answered with success; the last (FAT log create, ret 257) -> NV_ASSERT. So the FAT path
  and assert came from our replies never matching. md_fsd (ccci_mdinit 0x1ab74) builds the reply op word as
  `request op | 0xffff0000`; ours was the bare op. Port table in ccci_md_all.ko confirms FS tx ch15/rx ch14, q4/q4.
- k231 (pushed, untested): `lapismodem_state=20`: reply op word = op | 0xffff0000.
- **k231 result:** replies accepted; the modem now goes the Android way (FACTORY log, NVD_DATA). New ops: 0x1026
  CMPT_READ_EX (same 48-byte struct as CMPT_READ) and 0x100C MOVE (copy+overwrite 0x10001); unserved -> -1001 ->
  assert lid_error_handle.c 228 ("read data from file/cache fail", "read SYS info fail").
- k232 (pushed, untested): `lapismodem_state=21`: READ_EX reply [8]{done,err}[4]{size}[4]{n}[n]{data}[4]{handle}
  (md_fsd FS_CCCI_CMPT_Read_EX), MOVE as RAM copy.
- **k232 result:** READ_EX + MOVE work: MT00_001, DEV_INFO, MTBT_000, BITMAP, NV0S/NV01_000, MC00_008 read, boot
  count bt:1499 from NVRAM. Big requests (CMPT_WRITE Z:\BITMAP) come split (data[0] bit31 = more); served apart ->
  -1001 -> assert lid_error_handle.c 116. Op 0x1025 (T:\mtk_default) answered -9, no complaint logged.
- k233 (pushed, untested): `lapismodem_state=22`: pieces joined like md_fsd (first whole, later ones minus 20 bytes,
  last header in front).
- **k233 result:** NVRAM init passes (BITMAP written, MC00..MC10 read+moved, no NVRAM assert). A 16 KB READ_EX of
  NVD_DATA\MC04_012 got one 0x4040-byte reply -> assert ccismcore_ccci.c 869 0x4040 0xe00 0x4 (q4 packet max 0xe00).
- k234 (pushed, untested; built in `artifacts/.modem-k234`): `lapismodem_state=23`: replies > 0xd94 split like
  md_fsd (header with bit31 + op word + <=0xd80 body bytes per piece); MDLOG only for nv_boot_trace/nv_mini_dump.
- **Artifact clash (2026-12-13):** the modem builds k221..k233 were written into the existing GPU/UI-era dirs
  `artifacts/.xnu27-k221..k233` (Dec 10-11), overwriting their same-named files (cmdline.txt, kernel.macho,
  lapis27.adt, payload.bin, kNNa.img, kNNa.img.gz). The old `artifacts/.xnu27-k234` (Dec 11 UI build: k234a.img,
  k234-base.img, instrumented-k233-base.c, k234_image.py, ...) was deleted by mistake. Its README, result and patch
  survive in device/experiments/ui-k234-2026-12-11. Modem builds now go to `artifacts/.modem-kNNN` (new dirs only).
- **k234 result:** the 16 KB reply went in 5 pieces; the modem took piece 1 (seq 0x35), asserted on piece 2:
  `nccci ccci_error_code.c 168 0x201 0xf 0x36` (seq check). ccci_ccif.ko md_ccif_op_send_skb: ch word = ch |
  seq<<16 | 0x80000000, but for ch 0x21/0xf the assert bit is cleared while the modem is not READY (state 3).
- k235 (pushed, untested; `artifacts/.modem-k235`): `lapismodem_state=24`: FS replies with the assert bit clear.
- **k235 result: the modem boots under iOS, no assert.** ~1600 FS requests served (NVRAM, CALIBRAT, MC files moved
  X->Y), boot-ready control message on ch 0 (ffffffff 00000000), messages on ch 2/4/59/200 and "+EIND: 128" twice
  on ch 10. Port table (ccci_md_all.ko): ttyC0 = AT port rx 10 / tx 12 q5; ttyC1 42/43 q2; ttyC2 38/40 q1; ttyC3
  60/61 q1; ccci_aud 4/5; md_log_ctrl 6/8; ims* q6; ccmni0 data rx 20 / tx 22. Unserved: 0x101a GETDRIVE, 0x101c.
- k236 (pushed, untested; `.modem-k236`): `lapismodem_state=25`: from 30 s, AT / AT+CGMR / AT+CFUN? / AT+CPIN? on
  ttyC0 (read only, no radio on), AT text printed (6+ digit runs masked).
- **k236 result: AT works on ttyC0.** `AT` -> OK; `AT+CGMR` -> MOLY.NR17.R1.MP5.TC8.PR2.SP.V5.P55 (2026/11/18);
  `AT+CFUN?` -> 4 (radio off, as wanted); `AT+CPIN?` -> ERROR (SIM not brought up yet; Android's RIL does that with
  MTK init commands). Modem stable for 60 s, ~1600 FS requests, no assert.
- Committed k215-k236 as ee250ec. Android's RIL (user build) logs only a few AT names (CPIN?, CIREG?, EMDVER?,
  EGMR=, EINFO=, ...), not its SIM bring-up order (Android rebooted once to check, with the user's OK).
- k237 (pushed, untested; `.modem-k237`): `lapismodem_state=26`: AT+CMEE=1, CPIN?, ESIMS?, EUSIM?, ESLOTSINFO?,
  CFUN? from 30 s, CPIN? again at 50 s (all read only / error format).
- **k237 result:** CPIN? `+CME ERROR: 14` (SIM busy), `+ESIMS: 255`, `+EUSIM: 0, 2`, ESLOTSINFO both slots busy,
  CFUN 4. The modem's RPC 0x4002 (GET_TDD_GPIO_NUM) for GPIO_SIM1/2_HOT_PLUG/SIO/SCLK/SRST had gone unanswered.
  Pins (Android /proc/device-tree/gpio): SIM1 hot plug 46, SCLK 83, SRST 84, SIO 85; SIM2 47, 86, 87, 88.
- k238 (pushed, untested; `.modem-k238`): `lapismodem_state=27`: 0x4002 answered [ret 0][pin] (rpc_msg_handler
  layout, -5 if unknown), plus k237's SIM AT queries.
- **k238 result:** all 8 SIM GPIO numbers answered; SIM still busy (CME 14, ESIMS 255). Android: SIM pins unclaimed
  by Linux, mode 1 (preloader/LK), from pinctrl debugfs (mounted once for the read). Firmware AT names include
  +ESIMPOWER, +EBOOT, +ESIMTRAY, +ESIMEXIST, +ESIMMAP, +EFUN; "+EIND: 128" comes from l4root boot handler.
- k239 (pushed, untested; `.modem-k239`): `lapismodem_state=28`: SIM pin MODE/DIN registers read under iOS, then
  CMEE=1, ESIMPOWER?, EBOOT?, ESIMTRAY?, ESIMEXIST?, ESIMMAP?, EFUN?, CPIN? (+ CPIN? at 50 s).
- **k239 result:** SIM pins mode 1 under iOS (same as Android). iOS modem: ESIMPOWER? CME 10, ESIMEXIST 255, EFUN 0,
  CPIN CME 14. Android modem (ttyC0, free on Android): EFUN 1, CFUN 1, ESIMPOWER 11, ESIMS 1, ESIMEXIST 1, CPIN READY.
  Android ccci_dump: the RIL talks MIPC on ch216/217 (not AT); the SIM hot-plug EINT RPC round runs 200 ms after
  its first MIPC requests (0x0499 NW_GET_PS_TEST_MODE, 0x0003 SYS_AT, 0x04CF NW_GET_NETWORK_SCAN_SUPPORT_STATUS,
  0x0403 NW_SET_RADIO_STATE; names via libmipc.so mipcIdToString). Sys msg 0x110 = SWTP TX power (not SIM).
- k240 (pushed, untested; `.modem-k240`): `lapismodem_state=29`: AT+EFUN=0 (all radios off), then SIM queries.
- **k240 result:** AT+EFUN=0 made the modem run its SIM hot-plug EINT setup (as Android does after the RIL's
  NW_SET_RADIO_STATE). It then wrote Z:\NVRAM\NVD_DATA\LD6G_004; all 64 RAM overlays were in use, the write got -5
  (FS_TOO_MANY_FILES) and the modem asserted (NV_ASSERT 0xEF13, lid_error_handle.c).
- k241 (pushed, untested; `.modem-k241`): `lapismodem_state=30`: 512 overlays, overlay reuse across handles, every
  overlay/CMPT_WRITE said; then EFUN=0 + SIM queries.
- **k241 result: SIM READY under iOS.** After AT+EFUN=0 the modem said +ESLOTESIM, +ESIMS: 1,29 and
  ESIMPOWER 11, ESIMS 1, ESIMEXIST 1, CPIN READY (twice, to 52 s). EFUN 0, CFUN 4: radio still off. 88 RAM overlays
  used (64 was too few). No exception; the boot status SMC read 0/0 at 60 s (was 0x544300f1/0xed; unexplained).
  Next would be radio on (EFUN/CFUN=1), which transmits: only with the user's explicit OK.
- Committed k237-k241 as f3a58e4.
- k242 (pushed, untested; `.modem-k242`), first radio-on test with the user's OK: `lapismodem_state=31`, served
  120 s; SIM up as k241, AT+EFUN=1 at 40 s, CREG?/CEREG?/C5GREG? (status only), COPS?, CSQ, CESQ, EFUN? in turn
  each second, AT+EFUN=0 at 112 s.
- **k242 result: REGISTERED on the network under iOS.** After AT+EFUN=1 (40 s): first poll CREG/CEREG 0,0, from the
  second round on CREG 0,1 and CEREG 0,1 (home), C5GREG 0,0, COPS automatic on the home operator, AcT 13 (E-UTRA
  with NR dual connectivity). Signal weak indoors: CSQ 5-7, CESQ rsrq 15-18 / rsrp 26-30. AT+EFUN=0 at 112 s ->
  EFUN 0 (radio off again). No assert, no overlay shortage. Boot status SMC still reads 0/0 at the end.
  Next: data (default bearer address via CGPADDR, then ccmni0 to an iOS interface) or calls (dial + speech path).
- Calls first (user's choice). k243 (pushed, untested; `.modem-k243`, not the UI-era K243 CPU build):
  `lapismodem_state=32`, served 180 s, radio on 40-172 s, AT+CRC=1, CLIP=0, ECPI on; the user calls the phone;
  ATA 3 s after the first RING/+CRING, ATH 15 s later (no speech path yet); CLCC/CREG?/CEREG?/CSQ every 2 s.
- **k243 result:** the incoming call reached the modem: `+CLCC: 1,1,4,...` (MT voice call, ringing) for ~30 s, the
  caller heard ringing. No RING/+CRING/+ECPI on ttyC0 (indications go to another port), so it was never answered.
- k244 (pushed, untested; `.modem-k244`): `lapismodem_state=33`: CLCC every second; "+CLCC: n,1,4," -> ATA 2 s
  later, ATH 15 s after.
- **k244 result: FIRST CALL ANSWERED UNDER iOS.** CLCC showed the incoming call (state 4) at 99 s, ATA at 101 s,
  then `+CLCC: 1,1,0,...` (active) for 15 s, ATH -> OK, radio off at 172 s. No speech: the modem sent nothing on
  ccci_aud (ch4) during the call; on Android the audio HAL drives speech (A2M messages on ccci_aud ch5 + AFE routes
  between the codec and the modem PCM). Next: capture that on Android during a call (ccci_dump, tinymix, AFE regs).
- **Android call capture (2026-12-13, read only; device/captures/lapis_android_call_audio_2026-12-13.txt):** on
  Android the call was VoLTE (IMS); under iOS (no IMS) the network used a CS call. Speech routes while in a call:
  mic ADDA_UL ch1/2 -> PCM_1_PB (to the modem); modem PCM_1_CAP -> UL4 (VUL4 memory) -> ADSP "call_final" task ->
  DL_24CH -> I2SOUT4 (speaker amps); I2SIN4 -> UL3 (VUL3, amp echo ref); DL_24CH ch1/2 also into PCM_1_PB ch4/5.
  Speech_MD_Status 1, Speech_SCP_CALL_STATE 1, Handset Volume 0, PGA1 2 / PGA2 2. The HAL
  (audio.primary.mt6878.so, SpeechDriverNormal / SpeechDriverOpenDSP) sends A2M messages on /dev/ccci_aud
  (contents not logged) and a "Speech_A2M_Msg_ID" mixer control. Next: the A2M message sequence from the HAL.
- Speech protocol (audio.primary.mt6878.so, static): SpeechOnByApplication = parseSpeechParam(scenario) then
  sendPayload(MSG_A2M_SPH_ON 0x2F20, type 0x19, sph_info_t 0x80). ccci_aud wire format
  (speechMessageToCcciMessage): mailbox [0xffffffff][msg_id<<16|p16][ch 5][p32]; payload [0][len+6][ch 5]
  [(len+6)|msg_id<<16] + u16 0xA2A2, u16 type, u16 len, data (max 0xd6a). ccci_aud = tx ch 5 / rx ch 4, queue 0.
  sph_info_t: app, bt, rate enum, opendsp, path, param emi valid, u16 param size, u16 param index, u16 ext_dev,
  loopback flag/delay, u16 aec delay, mic delay, mute, u16 enh_dynamic_ctrl, usip size/index, ... smartPA cfg @84.
  Direct AFE routes exist without the DSP: I2SOUT4_CH1/2 <- PCM_1_CAP_CH1, ADDA_DL <- PCM_1_CAP, PCM_1_PB <- ADDA_UL.
  Interconnect regs from the call: 0x2d40/0x2d60 = 0x10000/0x20000 (PCM_1_PB_CH1/2 <- ADDA_UL), 0x2da4/0x2dc4
  (PCM_1_PB_CH4/5 <- DL_24CH), 0x2f04/0x2f24 (I2SOUT4 <- DL_24CH), 0x2390/0x23b0 = 0x4000/0x8000 (UL4 <- PCM_1_CAP).
- k245 (sent to the user, untested; `.modem-k245`): `lapismodem_state=34`: k244 + SPH_ON (opendsp 0, no EMI
  params, rate enum 0) 0.5 s after ATA, SPH_OFF (0x2F21 mailbox) 1 s before ATH; ccci_aud replies said in hex.
- Data path: ccmni ports use hif 2 (DPMAIF, 0x10014000, mediatek,dpmaif-ver 3, cap 4, infra blocks 0x1022c000-
  0x1022f000, SPI 238/259, cache/non-cache pools 0x190000/0x50000 allocated at run time), not CCIF. The firmware
  binds a bearer with AT+CGDATA="M-CCMNI",cid (also M-LHIF/M-MBIM/M-RNDIS). iOS side: a cellular-type ifnet
  (pdp_ip0) is the goal; hakios' en1 + in-kernel DHCP (Ethernet look-alike) is the quick fallback. Next for data: pull
  Android's ccci_dpmaif.ko (+ DPMAIF regs/pool addresses on Android) when the phone is back; mainline t7xx is a
  related reference.
- k246 (sent to the user, untested; `.modem-k246`): `lapismodem_state=35`: k245 + CGDCONT?, CGACT?, CGPADDR,
  CGCONTRDP, CGDATA=? at 60-68 s, CGACT?/CGCONTRDP at 120-122 s (read only). Supersedes k245 for the next test.

### Mobile data: DPMAIF (Android grab 2026-12-13, `lapis_dpmaif_grab.tgz`, kept in scratch only)
- **Source exists**: `reference/mt6878-device-modules` (github mt6878-devs/android_kernel_device_modules) has the
  whole MediaTek eccci driver: `eccci/hif/ccci_dpmaif_{com,drv_v3,bat,resv_mem}.c`, `ccci_dpmaif_reg_v3.h`,
  `eccci/port/port_net.c`, `ccmni/ccmni.c` (same code as the phone's not-stripped `ccci_dpmaif.ko`). Port from
  source, not RE. (No sound driver in it.)
- Hardware: DPMAIF v3, cap 4 (= use reserved memory), regs 0x10014000 (PD) + 0x1022c000..0x1022f000 (infra AO
  pieces), IRQ SPI 238 (`DPMAIF_AP_RX0`, Linux hwirq 270) and SPI 259; no `iommus` -> rings take physical addresses.
- Memory: cache pool 0x190000 + no-cache pool 0x50000, 4 KB aligned, anywhere in 0x40000000-0x130000000. iOS can carve
  its own (no Linux allocator involved).
- Clocks (clk-mt6878-bus.c, infracfg_ao 0x10001000): `ifrao_dpmaif_main` CG3 bit 26 (set 0xC0 / clr 0xC4 / sta
  0xC8); `ifrao_dpmaif_26m` CG4 bit 17 (0xE0/0xE4/0xE8). Mux `top_dpmaif_main_sel` topckgen CLK_CFG_11 bits 16-18,
  update bit 15 in CLK_CFG_UPDATE1 (0x8). Never touch DPMAIF regs while its gate is closed (bus hang).
- Rings (v3): RX 2 queues; BAT 16384 x 8 B (buffer addresses we give), PIT 32768 x 16 B (what arrived), TX 4 queues;
  DRB 2048 x 8 B. Android uses rxq0 + txq0/1 only for ccmni1/ccmni2.
- Start order (`dpmaif_start`): clocks -> drv_start (hw reset, txq_hw_init) -> rxqs_start (PIT/BAT base+size, en)
  -> bat_start (fill buffers) -> txqs_start -> drv3_hw_init_done + clear_ip_busy -> unmask irqs. Then
  `AT+CGDATA="M-CCMNI",cid` binds the PDN to a ccmni id.
- iOS side: cellular-type ifnet (pdp_ip0) fed by the RX PIT, TX into DRB; IP/DNS from AT+CGCONTRDP.
- Plan: k247 = read-only probe (gate status regs only; DPMAIF regs only if the gate reads open) -> k248 clocks on +
  read the DPMAIF id/status regs -> k249 rings + one ping (DNS) -> ifnet.
- k247 (sent, untested; `.modem-k247`): `lapismodem_state=36`: k246 + read-only DPMAIF clock probe (CG3 0x100010c8 bit 26, CG4 0x100010e8 bit 17, topckgen CLK_CFG_11) at 0/30/70 s. Supersedes k245/k246.
- k247 result: call answered (+CLCC 1,1,4 -> ATA), SPH_ON sent 0.5 s later -> **modem assert** `nccci
  ccci_error_code.c` 168 (0x201, ch 5, 0x100): our ch 5 packets used seq 0x100; the modem checks a per-channel
  sequence from 0. All channels stopped after that (BUSY 0x21). DPMAIF clocks already on under iOS (CG3 bit 26
  and CG4 bit 17 open, dpmaif_main mux 4). Default bearer up: CGCONTRDP gives the operator DNS pair and MTU 1500,
  no local IP in it; CGACT? empty; CGPADDR -> CME 100; CGDATA=? lists only "M-LHIF" (no M-CCMNI in the test list).
- k248 (sent, untested; `.modem-k248`): `lapismodem_state=37`: k247 with one ch 5 sequence counter from 0.
- k248 result: **no assert**; SPH_ON acked (M2A 0xAF20), modem then sends RAT INFO (0xAF75, p16 0x8002/0x8012) and
  network codec info (0xAF90, p16 0xc2; HAL processNetworkCodecInfo); call active 15 s; SPH_OFF acked (0xAF21).
  M2A ids from the HAL's processModemControlMessage jump table (0xAF70..0xAFA0; 0xAFA0 = MD Alive).
- **AFE source found**: `reference/nothing-mt6878` (NothingOSS device modules, partial clone) has
  `sound/soc/mediatek/mt6878/` incl. `mt6878-reg.h`, `mt6878-dai-pcm.c`, `mt6878-interconnection.h` (checked out
  4 files). Android call AFE: PCM1_INTF_CON0 0xd0 = 0x5f (on, mode B, 48 kHz, AFIFO), CON1 0xd4 = 0x280000;
  ADDA_UL_CH1/2 -> PCM_1_PB_CH1/2 (CONN102_0/103_0); PCM_1_CAP -> VUL4 -> ADSP -> DL_24CH -> I2SOUT4 (ETDM_OUT4).
  Direct route without DSP: CONN116_4/117_4 bit 4 (I_PCM_1_CAP_CH1 -> I2SOUT4 CH1/CH2).
- k249 (sent, untested; `.modem-k249`): `lapismodem_state=38`: k248 + `lapis_call_audio` (lapis_sound.c): speakers
  and mic kept up during the call, PCM_1 on, mic -> modem and modem -> speakers routed directly; undone at ATH.
- k249 result (user): **the caller's voice heard on the iOS phone's speakers** (downlink works through the direct
  AFE route PCM_1_CAP -> I2SOUT4). The far end hears crackle (uplink). Mic channel 1 live (peak24 5k..29k).
- k250 (sent, untested; `.modem-k250`): `lapismodem_state=39`: ADDA_UL_CH1 -> both PCM_1_PB channels (our mic
  path fills only channel 1; k249 routed CH2 too); channel 2's peak logged in the MIC lines.
- k250 result (user): still crackle at the far end; iOS-side sound quality poor in general (the speaker path, not
  only calls). Log: mic channel 2 live and louder than channel 1 (>100000 vs 4000-6000 peak24).
- k251 (sent, untested; `.modem-k251`): `lapismodem_state=40`: a 34 s call in four 8 s phases (`lapis_call_mode`):
  no mic / mic CH1 / mic CH2 / mic CH2 with the speakers' route off; the caller says which phase crackles.

- k251 result: the far end heard crackle already in the no-microphone phase, then the voice over it, so the
  noise is the PCM link, not the mic. Android's call AFE dump also has PCM_0 on as clock master (0xc0 = 0x9f)
  and AUDIO_ENGEN_CON0 0x14 = 0xb; we had neither. Android's uplink is CH1 -> PB_CH1 + CH2 -> PB_CH2.
- k252 (lapismodem_state=41, artifacts/.modem-k252, gz e098bbe6 img / 01326e6c gz): PCM_0 0x9f + ENGEN |= 0xb in
  the call; phases 8 s each: no mic, two channels, two channels speakers off, two channels; MON (0xc8) each second.
- k252 result: NO CRACKLE. The fix is PCM_0 on as clock master (0xc0 = 0x9f) during the call; ENGEN was already
  0xb under iOS. Two-channel uplink (mode 4) carries the voice clean. MON (0xc8) reads 0xc (both PCM1 FIFO
  overflow bits) the whole call, harmless; Android's dump had 0x8. Call audio both ways now works.
- k253 (lapismodem_state=42, artifacts/.modem-k253, img acf79736 / gz 19d8a565): normal calls. Radio stays on,
  AT+CLCC each second, a ringing call answered after 2 s with call audio mode 4 + SPH_ON; the call lasts until
  the other side hangs up (CLCC lists none, or NO CARRIER; 60 min safety ATH), then waits for the next call.
  Idle CLCC/RX/RCHNUM chatter is not logged after 44 s.

## Outgoing calls from the Phone app (started 2026-12-13)
- Path: MobilePhone -> callservicesd (runs) -> CoreTelephony XPC -> CommCenter (NOT on this root; would want
  Apple's baseband). Bridge point: callservicesd's CSDCoreTelephonyClient (+ CSDCTCallCapabilities,
  CSDTelephonyCallCapabilities). Plan: kernel call API (dial/answer/hangup/state) + a callservicesd hook dylib.
- k254 (artifacts/.modem-k254, img f26acf72 / gz e11d73d9): k253 kernel + libhakios-cttrace.dylib in callservicesd
  (device/xnu27-userland/cttrace.c): lists those classes' methods + delegate protocols, traces their calls
  (digits masked). Root backup: ~/ios27/root26-darwin.apfs.pre-k254, inject.conf.pre-k254.
- k254 result: callservicesd aborted at start 4 times (NSMallocException: +[CoreTelephonyClient allocWithZone:]
  failed under the class-method hooks). Useful: CSDCoreTelephonyClientDelegate = subscriptionsDidChangeForClient:,
  client:subscription:callCapabilitiesDidChange:, client:capabilitiesDidChange:, client:subscription:
  capabilitiesDidChange:, client:circleDeviceInfoDidChange:, emergencyCallbackModeDidChange...; CSDTelephonyCall
  CapabilitiesDelegate = telephonyCallCapabilitiesChanged. Full method lists in the k254 log.
- k255 (artifacts/.modem-k255, img 85ba304e / gz cd1a23c1): cttrace hooks instance methods only.
- k255 result: callservicesd still aborted (14 restarts), same NSMallocException; the Phone app shows a white
  screen (it waits on callservicesd). Cause: the hooked -.cxx_construct (object construction; nil = failed).
- k256 (artifacts/.modem-k256, img b6bd1356 / gz 36fdb0d0): cttrace skips selectors starting with '.' or '_'.
  If the Phone app is still white with callservicesd alive, take libhakios-cttrace out and check it opens at all.
- k256 result: callservicesd stays up; the Phone app opens and dialing reaches callservicesd as a TUDialRequest in
  -[CSDDialingInterventionController interveneIfNeededForDialRequest:] (B24@0:8@16), then dies (no CT contexts/
  subscriptions). TUCallCapabilitiesState: supportsBasebandCalling YES, cellular data NO.
- k257 (lapismodem_state=43, artifacts/.modem-k257, img 631cac04 / gz 0b5ed21e): kernel hw.cell.dial (string, W
  anybody) / hw.cell.hangup / hw.cell.state; device/xnu27-userland/cell.c (libhakios-cell.dylib in callservicesd)
  wraps that method and writes the handle's digits to hw.cell.dial; kernel sends ATD<n>; with call audio + SPH_ON.
  Dial again during a call = hang up (3 s debounce). Number never logged. Root backup root26-darwin.apfs.pre-k257.
- k258 (lapismodem_state=44, artifacts/.modem-k258, img 3a935d77 / gz 03b95c8e): the call screens. device/xnu27-userland/
  cellui.m (replaces cell.c as libhakios-cell.dylib in callservicesd): a public-API CXProvider ("Cellular") made 8 s
  after callservicesd starts; polls hw.cell.state every 250 ms -> reportNewIncomingCall (number from hw.cell.number),
  outgoing connecting/connected, ended; actions answer/end/mute -> hw.cell.answer/hangup/mute; the Phone app's dial
  request -> CXStartCallAction via CXCallController. Kernel: hw.cell.ui=1 -> incoming calls wait for hw.cell.answer;
  decline -> ATH. Fallbacks: incoming report error -> auto answer; start transaction error -> hw.cell.dial direct.
  Root backup root26-darwin.apfs.pre-k258. Unknown: whether CallKit accepts a provider inside callservicesd itself.
- k257 result: OUTGOING CALL FROM THE PHONE APP WORKS. Dial request (3 characters) -> hw.cell.dial -> ATD; CLCC dialing
  (stat 2) then active (stat 0) ~3 s later; dialing again hung it up after 26 s (SPH_OFF, ATH). callservicesd stable.
- k258 result: provider made + began, but CallKit refused it: incoming report error com.apple.CallKit.error 0,
  start transaction requesttransaction error 1 (unentitled). Fallbacks worked (auto answer, direct dial; both calls
  ran, ended on remote hang-up). No app on the root declares voip; Apple's own providers in callservicesd are
  in-process (CXInProcessCallSource faceTime/superbox/tinCan, CXInProcessProvider).
- k259 (artifacts/.modem-k259, img 74ccd050 / gz ba9fcb00): provider made as CXInProcessProvider when present
  (hw.cell.ui=2 while trying; a restarted callservicesd that finds 2 uses CXProvider), + at 20 s a dump of CX*
  provider/call-source/controller/host/transaction classes and callservicesd's CallSource/ProviderManager classes.
- k259 result: CXInProcessProvider -initWithConfiguration: -> nil; hw.cell.ui stuck at 2 so the kernel waited (no
  answer, no screen). Dump (scratch ckdump.txt): CXInProcessCallSource -initWithIdentifier:bundleIdentifier:
  fallbackLocalizedName: (property provider); CXInProcessProvider -initWithConfiguration:callSource:;
  CXCallSourceManager -initWithDelegate:queue:, -addCallSource:, -callSource:requestedTransaction:completion:.
- k260 (artifacts/.modem-k260, img 5afaa867 / gz d6779919): cellui.m catches callservicesd's CXCallSourceManager
  (swizzled init / addCallSource:, logs every source added), makes an in-process source "com.apple.coretelephony"
  (bundle com.apple.mobilephone) + CXInProcessProvider, adds it. Crash ladder via hw.cell.ui 2 -> way 1
  ("com.lapis.cellular"), 3 -> none (ui 0). Dial hook waits 2 s for a start action, then asks the manager for a
  transaction, then dials direct. Kernel waits for the screen only when hw.cell.ui == 1.
- k260 result: IOS CALL SCREENS WORK (2026-12-14). In-process source "com.apple.coretelephony" (next to FaceTimeProvider
  and TinCan) accepted: incoming call reported (error none) -> screen -> answer action -> ATA; end action -> ATH;
  Phone app dial -> start-call action here directly -> ATD; alerting/ended reported. Audio still speakers-only.
- k261 (artifacts/.modem-k261, img 0e3a7abf / gz 0908c48c): earpiece = the top TFA amp (tfa98xx.cnt device 1 RCV =
  6-0034, device 2 SPK = 6-0037; Android's call uses I2SOUT4 with "RCV Mux" Open). In a call with hw.cell.speaker 0
  the feeder thread stops amp 0x37 (0x00 = 0xf250), 1 -> 0xf258 (boot-arg lapiscall_spk_amp). Downlink level:
  MSG_A2M_SPH_DL_DIGIT_VOLUME 0x2F00, quarter dB, = -(HAL volume below full, cap 40 dB) - 6 dB on the earpiece
  (lapiscall_rcv_db). cellui.m wraps -pickRoute: / -pickRoute:error: (callservicesd classes + TURouteController) and
  CSDCallStateController pickLocalRoute...: isSpeaker/isReceiver -> hw.cell.speaker; logs the route list at picks
  and dumps CSDRouteManager / TURoute / CSDRouteController at 25 s.
- k261 result: user "nothing changed". Amp 0x37 read back 0xf250 (AMPE off) but no audible change; 0x2F00 sent
  (no 0xAF00 ack seen, no modem error); HAL volume stayed 0 dB below full in the call; no route pick seen (picks go
  through -[CSDRouteController pickRouteWithUniqueIdentifier:shouldWaitUntilAvailable:routeSelectionProvenance:]).
- k262 (artifacts/.modem-k262, img 2d133624 / gz 644cfda0): SPK amp powered down (0x00 = 0xf251) on the earpiece,
  full start sequence to come back; CSDRouteController pick + updateStateWithCalls: wrapped (routes logged);
  iOS call volume via AVSystemController getActiveCategoryVolume:andName: -> hw.cell.volume (0..100, 0.3 dB/pt).
- k262 result (2026-12-14): EARPIECE WORKS (top amp only, 0x37 powered down 0xf251) and the VOLUME BUTTONS set the
  call level (AVSystemController active category "Audio/Video" volume -> 0x2F00). iOS offers 0 audio routes, so the
  Speaker button picks nothing. The keypad was pressed (DTMF action failed: not implemented).
- k263 (artifacts/.modem-k263, img 549e48fd / gz 7c6f9e4b): TURoute "iPhone" (receiver, default) + "Speaker" made with
  -initWithUniqueIdentifier:name:, returned where route lists are empty (CSDRouteController routesByUniqueIdentifier,
  CSDCallStateController handleLocalRoutesByUniqueIdentifierUpdated: / localRoutesByUniqueIdentifier: if the type
  encodings match); picks of them handled in our wrappers (hw.cell.speaker, picked flags, state controller told).
  Keypad: CXPlayDTMFCallAction -> hw.cell.dtmf -> AT+VTS=<c> every 300 ms (not logged).
- k263 result (2026-12-14): SPEAKER BUTTON WORKS (fake TURoutes), KEYPAD WORKS (AT+VTS). Bug: hang-up from iOS only
  closed the screen; ATH got OK (no ERROR) but the call went on (likely +CVHU ignores ATH). Also "Speaker" stayed
  picked into the next call (start action sets state itself, poll missed idle->call).
- k264 (artifacts/.modem-k264, img 3f99a9c3 / gz 734a3118): end = AT+CHUP at end_t+1 s, CLCC; ATH if still listed;
  CLCC; AT+CHLD=1 if still listed; CLCC; result said at +3 s. Fake routes reset on start/incoming/end.
- k264 result: after AT+CHUP the modem echoed it and then said NOTHING more on the AT port (ATH / CHLD / CLCC / next
  ATD never echoed; speech messages kept coming) -> no more calls. Same in k263 after the 1st AT+VTS (2nd VTS and
  ATH never echoed) -> the "call goes on" was the stuck port. k262's ATH worked (next call dialed fine).
- k265 (artifacts/.modem-k265, img 90a5bbbe / gz af8ec143, k264's root): ATH again (+CLCC check, ATH once more),
  every AT line said from the hang-up to the reset; AT+VTD=2 before the first tone (theory: +VTD 0 = endless tone
  blocks the AT processor).
- k265 result: call without keypad: hang-up + redial OK (ATH works). With keypad: AT+VTD=2 -> +CME ERROR: 100;
  AT+VTS=1 -> OK; then the AT port silent again (no CLCC, no ATH echo) while speech acks continue.
- k266 (artifacts/.modem-k266, img 3fca2702 / gz 27452505, k264's root): ring_watch(5) each second in normal mode:
  RX ring 5 with bytes but no notice -> said + drained; TX ring 5 read pointer not moving -> said + re-notified.
- k266 result: ring watch never fired (rings fine). 1 tone: VTS OK at once (call 2) or no OK until the hang-up (call 3,
  ATH still worked). 3 tones (call 4): VTS echoes, no OKs, then silent for good (no ATH echo). Cause (theory): CLCC
  each second / next VTS sent while a VTS runs aborts it (V.250) and wedges the modem's AT task.
- k267 (artifacts/.modem-k267, img 404110a2 / gz 8417f952): at_busy from send_at to a final result (OK, ERROR,
  +CME/+CMS ERROR, NO CARRIER, BUSY, NO ANSWER, CONNECT), 8 s timeout; periodic CLCC, VTD and VTS wait for it;
  hang-up ATH does not wait.
- k267 result (2026-12-14): FIXED. 5 keypad tones, 4 calls all hung up ("the call is gone"), redial fine, no 8 s
  timeouts. Calls now: iOS screens, earpiece/speaker button, volume buttons, mute, keypad, hang-up.

### Mobile data, k268+ (2026-12-14)
- Android capture (`artifacts/.data-cap1/data_cap.sh`; `svc data` refused on Android 17, radio log empty on the user
  build): IPv4 internet on ccmni2 (/8 address, default route), IPv6 on ccmni1 (RA); DPMAIF dmesg: txq 0-3 2048 each
  (q0/q1/q3 used), rxq0 only.
- Vendor RIL strings (OS3.0.309 super.img -> vendor_a erofs, extracted to ~/android-vendor-extract, not in repo):
  `AT+EAPNACT=1,"<apn>","<type>",<n>...` (activate -> aid), `AT+EAPNACT=0/2/3/4/5,<aid>`, `AT+EPDN=<aid>,"addr"|"mtu"|
  "ran"|"deact_info"`, `AT+EPDN=<aid>,"ifst",<n>` (bind to ccmniN), `AT+EIF=<n>,"ifst",...`, `AT+EGPCORDP`, `AT+EIPRL?`,
  `AT+EAPNSET`, `AT+EIAAPN`. netagent does the interface side.
- DPMAIF regs (runtime FDT order -> eccci of_iomap): 0 ao_ul 0x10014000 (ao_dl +0x400, ao_md_dl +0x800), 1 pd_ul
  0x1022d000 (pd_misc +0x400, mmw_hpc +0x600, ao_msic_sram +0xE00), 2 pd_md_misc 0x1022c000, 3 pd_sram 0x1022e000.
- k268 (artifacts/.modem-k268, img 16e3a803 / gz 2a029474): from 60 s, idle: CGDCONT?, CGACT?, CGCONTRDP, EAPNACT?,
  EAPNACT=?, EPDN=0/1/2 "addr", EPDN=0 "mtu", EPDN=?, EIPRL?, CGPADDR, EGPCORDP=0, CGDATA=? (answers said); at 59 s the
  DPMAIF regions dumped if CG3 bit 26 / CG4 bit 17 are open.
- k268 result: the DPMAIF registers read fine with both gates open (pd_misc +0x6c = 0x20171111, the IP version; the
  rest mostly zero: not set up by the AP). The network's default bearer is up (CGCONTRDP cid 0, bearer 5, 2 DNS,
  MTU 1500, no local address); CGACT? empty; EAPNACT? / EAPNACT=? / EPDN=?, "mtu", EIPRL?, CGPADDR -> CME 100;
  EPDN=0/1/2,"addr" -> CME 0 (no AP PDN); EGPCORDP=0 OK; CGDATA=? only "M-LHIF".
- RIL disassembly (RmcDcCommonReqHandler::activatePdn): `AT+EAPNACT=1,"<apn>","<profile type>",<cmdIndex>`
  (cmdIndex from the APN table synced with AT+EAPNSET), multiline answer prefix "+CGEV: ME PDN ACT ".
- k269 (artifacts/.modem-k269, img 59f4e604 / gz e005cd88): from 60 s, idle, one at a time: CGDCONT? (the APN),
  EAPNSET?, EAPNSET="<apn>",1,"","" (-> +EAPNSET: idx), EAPNSET op 2 (type=default, IPV4V6), EAPNACT=1,...,"default",
  idx, CGACT?, CGCONTRDP, EPDN=<aid> "addr"/"mtu"/"ran", CGPADDR, CGDATA=?. No "ifst" (DPMAIF not set up).
- k269 result: EAPNSET op 1 and op 2 -> OK (no +EAPNSET: line); EAPNSET? -> CME 100; EAPNACT=1,...,"default",0 ->
  +CME ERROR: 5873 (0x16f1; RmcDcUtility::convertFailCauseToRilStandard passes it through as is). syncApnItem sends
  op = item value and op + 1 (user/pwd, then the params, answer prefix "+EAPNSET:").
- k270 (artifacts/.modem-k270, img 7af81da1 / gz 70060d4b): EAPNSET / EAPNSET=? / EAPNACT=? queries, EAPNSET op 1/2,
  then EAPNACT cmdIndex 1, 2, and type "default,supl" (stops at the first +CGEV: ME PDN ACT), EPDN addr/mtu, CGPADDR=0.
- k270 result: EAPNSET bare -> OK; EAPNSET=? / EAPNACT=? -> CME 100; EAPNACT index 1, 2, "default,supl" -> +CME ERROR:
  5841 (index 0 was 5873); AT+CGPADDR=0 -> the default bearer's IPv4 address (carrier private range): the attach PDN
  already has an address. No +EPDN / +CGEV URCs anywhere.
- RIL: "Single SIM project, send EDALLOW=1 at boot time"; requestSyncDataSettingsToMd sends AT+EDALLOW=2,<sim> and
  AT+ECNCFG=<dataOn>,<dataRoaming>,,<persist.vendor.radio.imstestmode>. iOS never sent either.
- k271 (artifacts/.modem-k271, img d97d0eb3 / gz 73ecc495): EDALLOW? ECNCFG? EDALLOW=1, ECNCFG=1,0,,0, then EAPNSET op
  1/2, EAPNACT index 1 / 2, CGACT?, CGCONTRDP, EPDN addr/mtu (if an aid), CGPADDR=0, EDALLOW?.
- k271 result: EDALLOW? / EDALLOW=1 -> CME 100 (not on this modem); ECNCFG=1,0,,0 -> OK; EAPNACT index 1 / 2 still
  +CME ERROR: 5841. (The RIL's own 0x16d1 is only an RFX_ASSERT line number, not this cause.) Next: capture the RIL's
  real AT traffic on Android with an airplane-mode toggle (artifacts/.data-cap2/data_cap2.sh).
- data_cap2: `cmd connectivity` / `settings` fail from Termux su ("Failed transaction"), so no toggle. The radio log
  DOES carry every AT line ("[0] AT> ... (RIL_CMD_READER_n)", several AT channels), but the boot-time data setup had
  rolled out of the buffer. The RIL also gets "RECV MSGID=4302 [INTERNAL_EIF_IND]" binary messages (the interface
  events come as messages, not AT text). data_cap3.sh: the user toggles airplane mode by hand, 90 s capture.
- data_cap3 (airplane toggled by hand) — the answer: Android's RIL brings data up with **MIPC binary messages, not
  AT** (libmtkmipc-ril.so + libmipc.so, over ttyCMIPC0..9 = CCCI channels MIPC0 RX 214 / TX 215 .. on the AT queue
  DATA_AT_CMD_Q). Sequence: DATA_SET_DATA_ALLOW_REQ 0x020d/CNF, DATA_RETRY_TIMER_REQ 0x021b, DATA_ACT_CALL_REQ
  0x0201 -> CNF 0x0202, DATA_GET_QOS_REQ 0x0221; the modem sends INTERNAL_EIF_IND 0x4302 (interface up/addresses,
  handled by NetAgentService). Internet came up on ccmni1 (interfaceId 1, transIntfId 101), IMS on ccmni2 (202).
- MIPC message (libmipc mipc_msg_init_with_txid / serialize / add_tlv): header 16 B {u32 magic 0x24541984,
  u16 pad[2], u8 sim_ps_id, u8 flag, u16 msg_id, u16 txid, u16 payload_len}, then TLVs {u16 type, u16 len, value},
  each padded to 8 B ((len + 4 + 7) & ~7). TLV type bit 15 = optional/secret (user/pwd).
- DATA_ACT_CALL_REQ TLVs (RmmDcEventHandler::requestSetupDataCall): 0x101 APN str, 0x102 u32 apn type bitmask,
  0x103 u8 pdp type, 0x104 u8 roaming pdp type, 0x105 u8 auth type, 0x8106 user str, 0x8107 password str,
  0x108 u8 0x7f, 0x109 u32, 0x10a u8 0, 0x10c u32, (0x10d 672-byte struct, 0x10f u32 on some paths); sync call,
  timeout 900 s. data_cap4.sh captures the unmasked dumps to fill the values.
- data_cap4 (unmasked MIPC dumps, kept in scratch only): TLVs are 8-byte aligned. DATA_SET_DATA_ALLOW_REQ has no
  TLVs (CNF tlv 0 = 0). Internet DATA_ACT_CALL_REQ (sim_ps_id 1): 0x8106/0x8107 9-byte user/password (blanked by
  the RIL log), 0x010f u32 0, 0x0108 u8 0x7f, 0x0101 APN (NUL-terminated), 0x0109 u32 0x7ffdffff, 0x0102 u32 1
  (default), 0x010a u8 0, 0x0103 u8 3, 0x010c u32 0, 0x0104 u8 3, 0x010d 672 B {u8 0, u8 strlen(apn), u16 0,
  apn...}. IMS: 0x010f 0, 0x0102 2, 0x010a 3, 0x010d with "ims". CNF: tlv 0x0000 result 0, then the PDN's fields
  (0x0100 id, 0x0101 APN, 0x0123 MTU 1500, 0x8121 / 0x810e addresses, 0xfffd.. DNS ...). The modem then sends
  INTERNAL_EIF_IND 0x4302 (0x0100 u32 e.g. 802, 0x0108 u8 cmd, 0x0101 u8 interface).
- k272 (artifacts/.modem-k272, img ae707bb3 / gz ada4723d): kernel sends MIPC on ch 215 (ring 5, own seq),
  says every MIPC message from ch 214..232: CGDCONT? (APN), DATA_SET_DATA_ALLOW_REQ, DATA_ACT_CALL_REQ (no auth;
  retried with the user/password from Android's request if the result is not 0), then CGPADDR=0, CGCONTRDP.
- k272 RESULT: MIPC works. DATA_SET_DATA_ALLOW CNF result 0, DATA_ACT_CALL CNF result 0; the modem says
  `+EIF: 101, ifup, 1, <IPv4>, 0` and `+EIF: 101, mtu, 1500` (transIntfId 101 = ccmni1). CNF TLVs: 0x0121 our IPv4,
  0x0104/0x7fff gateway, 0x010e/0x010f (= 0x7ffd/0x7ffe) the two DNS servers, 0x0123 MTU, 0x012a interface 101.
  The PDN is up for the AP; packets now need DPMAIF.
- k273 (sent, untested; `.modem-k273`, `lapismodem_state=45`): DPMAIF v3 started right after the modem's start call
  (Android's BOOT_WAITING_FOR_HS1 point), ported from drv3_start / dpmaif_rxq_hw_init / dpmaif_bat_hw_init /
  drv3_txq_hw_init / ccci_drv3_hw_init_done. Rings in 4 MB at 0xe8000000 (non-cached): PIT 2048, BAT 1024 x 2 KB,
  fragment BAT 256 x 2 KB, txq0 DRB 256; modem bus remap from md base 0xd0000000. Polled (no IRQ). Test: 2 s after the
  DATA_ACT_CALL CNF, three DNS queries (UDP 53, channel 1) to the first DNS server; every PIT entry is logged.
- k273 RESULT: DPMAIF started cleanly (CODA 0x20171111, all init polls passed, BAT wr 1023). The three DNS queries
  left: UL ch0 read index went 0 -> 4 -> 8 -> 12 words (2 DRBs each) within 10 ms. Nothing came back: PIT write
  index stayed 0, BAT read 0, DL idle. No modem complaint, calls/AT unaffected. Android's NetAgent sends nothing
  back to the modem after +EIF ifup (it only sets up ccmni), so no missing handshake found there.
- k274 (pushed, untested; `.modem-k274`): k273 + full DPMAIF register dumps after start and 1 s after each send,
  the PIT and buffers scanned straight from memory every 50 ms, and DNS queries alternating with pings to 8.8.8.8.
- k274 RESULT: still nothing received (PIT memory all zero). Registers by 1 s after the first send: UL L2 status
  0x8421 (q0 done, q0 empty, q0 MD NOT READY, q0 MD POWER NOT READY), L1 status 5; AO_UL CHNL_ARB0 0x101 -> 0 and
  AP_MISC CG_EN 0x7f -> 0x2 (someone cleared them after our start); the modem side came up (PD_MD_MISC+0x100
  DL_RB_PIT_INIT 0x400000a3, AO_MD_DL+0 0x10c0c). The UL engine did read our DRBs and packet buffers (pd_ul debug
  shows our DRB/data addresses).
- k275 = k274 without the haptic boot buzz. k276 (pushed, untested): regs at loop 0/30/60 s, ARB0/CG_EN written back
  and UL/DL status cleared before each send and read 10 ms later, first send 10 s after the PDN is up.
- k276 RESULT: ARB0 stays 0x101 until the first send; each send sets UL status 0x8421 (MD not ready + MD power not
  ready on q0) and the hardware turns ARB0 to 0 within 10 ms (written back before each send: same each time). The
  modem's side came up between loop 0 and 30 s (PD_MD_MISC+0x100 0x400000a3) and CG_EN went 0x7f -> 2 then.
  Android's boot log: drv3_infra_ao_com_set (DPMAIF start) at 8.014 s, BEFORE the MD MTCMOS off/on (8.021 s); its
  live txq status is 0xf (all four queues), internet traffic on ccmni1/ccmni2.
- k277 (pushed, untested): DPMAIF started before the modem power cycle, all four txqs with DRB rings.
- k277 RESULT: same (UL status 0x8421 on every send, ARB0 -> 0, no RX). Register diff after start vs +60 s: the
  modem's own DPMAIF set-up (between loop 0 and 30 s) rewrote AP-side registers too: AO_UL_AP_DL_UL_IP_BUSY_MASK
  (ao_ul+0x9c) 0 -> 1, CG_EN 0x7f -> 2, AO_DL LRO trigger/PKTINFO/REORDER/LROPIT thresholds, UL_RESERVE_RW 0x10010.
  We never did Android's dpmaif_wakeup_source_init (infra_ao+0xc00 |= 3 << 12, bit 13 cleared).
- k278 (pushed, untested): the wake source init in dp_start; before each send ao_ul+0x9c = 0 and AP IP busy cleared.
- k278 RESULT: infra_ao+0xc00 0x3000 -> 0x1000; IP busy mask found 1 before send 1 and cleared (0 after); CG_EN
  write 0x7f does not stick (reads 2). Same UL status 0x8421 on every send, no RX.
- k279 (pushed, untested): DPMAIF AP side not started at boot; set up only when the PDN comes up (MIPC 0x0202 OK),
  after the modem's own DPMAIF set-up.
- k279 RESULT: AP side set up after the PDN (modem's side already up): CG_EN 0x7f held until the first send, then
  the same 0x8421 and ARB0 0; DL status 0x8 (PIT count length error) once right after start; no RX.
  Re-read of Android: MD_NOTRDY is not even an enabled UL interrupt there and q0 DONE comes with it; PWR_NOTRDY is
  "normal" (masked on sight). So UL is probably delivered; the problem is that nothing comes back. Lapis
  dpmaif-cap = 4 (reserved memory only: no LRO / 2nd rxq), so the plain PIT is right. Our DL settings match
  Android's v3 functions; DRB message/PD layouts match; channel id = ccmni index (port_net.c data[0]).
- k280 (pushed, untested): 12 sends, a DNS + ping pair on each DRB channel id 1 0 2 3 4 5.
- k280 RESULT: no reply on any DRB channel 0-5. FOUND: the source address we used (MIPC 0x0202 TLV 0x0121) is NOT
  the PDN's address: +EIF ifup and +CGPADDR give the one in TLV 0x0104 (also 0x7fff); 0x0121 is another address in
  the same /16. DNS servers are right (0x010e/0x010f, = +CGCONTRDP). Every packet so far had a wrong source address.
- k281 (pushed, untested): source address from TLV 0x0104; channels 1 1 0 2 1 1.
- k281 RESULT: with the right source address still no reply. The UL counters say every packet left: ul_sram+0x90
  counts packets (12), +0xa0 bytes (690 = 6 x 55 + 6 x 60); ao_md_dl+0x64 0 -> 0x300 after the first send; no DL.
- k282 (pushed, untested): before the modem power cycle, dump every DPMAIF block as Android left it (warm reboot
  from Android with mobile data on), to compare with ours.
- k282 RESULT: Android's DPMAIF is reset on its way down (rings, ring bases, remap all zero after the warm reboot);
  only a few config words survive (pd_misc CG_EN 0x22, pd_dl +0x6c 0x1a004, +0x98 0x200000, +0xa4 0x15000000,
  ul_sram/pd_md_misc mostly zero; pd_md_misc 0x120-0x184 has words we never dumped). Not enough to compare.
  Next: Android writes every DPMAIF register to /proc/ccci_dump when its modem stops (ccci_hif.c state
  WAITING_TO_STOP -> dump_status(DUMP_FLAG_REG) -> drv3_dump_register): a modem restart on live Android
  (cmd phone restart-modem, needs an OK) would leave the live data-path registers there.
- Modem-restart attempt on Android (2026-12-14): `cmd phone restart-modem` is refused even as root (user build);
  ccci_mdinit resets only through RIL/ioctl paths, no safe switch. /proc/ccci_dump held no DPMAIF register dump.
  The shipped ccci_dpmaif.ko has exactly the reference source's functions (only readl/init/cleanup extra).
  No reply also did not arrive on CCIF. Next idea: Android's radio logcat during a mobile-data off/on, to see the
  full RIL -> MIPC sequence for a data call (something after DATA_ACT_CALL we do not send).
- Android data off/on (svc data, 2026-12-14): the RIL's MIPC for a data call is DATA_SET_CONFIG_REQ (0x0211),
  DATA_RETRY_TIMER_REQ (0x021b), DATA_ACT_CALL_REQ (0x0201) -> INTERNAL_EIF_IND (0x4302) + CNF, then
  DATA_GET_QOS_REQ (0x0221) and AT+EGMC endc; nothing else goes to the modem (NetAgent only configures netd).
  Android logs every MIPC message under logcat tag "AT" (SEND/RECV MSGID=.. [NAME]). Android's internet PDN was
  transIntfId 202 -> ccmni2, then interface 3 -> ccmni3 after the toggle (interface = transIntfId % 100).
  We never send DATA_SET_CONFIG_REQ. Android's DPMAIF hw reset (infra_ao 0x208 bit 15 clear, RST0 PD, 0x130/0x134)
  runs only on stop; the dpmaif node has no hw-reset-ver.
  DATA_SET_CONFIG_REQ payload (Android): TLV 0x0100 u8 = 1 with mobile data on / 0 off, 0x0101 u8 0, 0x0103 u8 0.
- k283 (pushed, untested): a "@config" data step sends DATA_SET_CONFIG_REQ (mobile data on) before DATA_ALLOW.
- k283 RESULT: DATA_SET_CONFIG_REQ (mobile data on) answered result 0, DATA_ALLOW 0, ACT_CALL 0, +EIF ifup; the
  same: 12 packets counted out, UL status 0x8421 + ARB0 0 at the first send, no PIT write, no reply.
  Still open: what "MD not ready" (UL L2 bit 10/15) really means on this modem; the HW reacts at the first send
  (ARB0 -> 0, CG_EN 0x7f -> 2, ao_md_dl+0x64 -> 0x300). Runtime data + feature query are Android's copy.
- 2026-12-14 Android live DPMAIF dump without a restart: `echo dpmaif > /sys/kernel/ccci/mdsys/dump` then
  /proc/ccci_dump (REGISTER LOG REGION). Diff against ours: same config apart from ring sizes (Android PIT 32768,
  BAT/FRG 16384, DRB 2048 per txq, buffers above 4 GB); Android also has UL ARB0 0 and UL_CHNL_ARB1 0x3f00 (set by the
  modem; the AP source never writes it). So ARB0 -> 0 at our first send is normal.
- k284: the modem sends RPC 0x400d IPC_RPC_CCCI_LHIF_MAPPING {ccmni, lhif queue} right at DATA_ACT_CALL; through k283
  we answered FS_NO_OP. Android answers 0,0 (ccci_rpc_remap_queue). k284 answers OK and logs the mapping.
- k284 RESULT: MOBILE DATA PACKETS WORK. The modem asked LHIF_MAPPING ccmni1 -> lhif queue 2; answered OK. Then all 8
  packets on channel 1 (4 DNS queries, 4 pings to a public address) got replies through the DL PIT/BAT (DNS 71 bytes,
  ICMP echo reply 60 bytes); channels 0 and 2 got none (expected: the PDN is ccmni1). The missing piece through k283
  was only the RPC 0x400d answer. Next: an iOS network interface (pdp_ip0) over DPMAIF channel 1.
- k285: en1 for iOS over DPMAIF. lapis_cell.c = hakios cell.c (Qualcomm IPA en1: kernel ARP + DHCP answers, configd
  treats it as USB Ethernet) with hakios_ipa_* -> lapis_dp_* (lapis_modem_state.c): TX one 2 KB slot per DRB pair on
  the PDN's ccmni, RX PIT/BAT polled from en1's thread with buffers given back; DNS 1+2 from CNF TLVs 0x010e/0x010f.
  Started at the DATA_ACT_CALL CNF; the k273-k284 tests are off. Packet contents never logged. Test with Wi-Fi off.
- k285 RESULT: en1 attached, link up, session UP with address + both DNS, but configd never sent DHCP (no "cell: DHCP"):
  configd lists only interfaces it finds as IONetworkInterface objects in IOKit (hakios makes them for en0 only,
  BoardWLAN.cpp). Apple TV said no internet; Safari's black screen is a separate rendering issue.
- k286: apply.py 24 (lapis_cell_iokit): HakiosEthernetStart() = IOEthernetController + IONetworkInterface (en1,
  type 6, unit 1, built-in) under the platform; net.c calls it for non-radio links.
- k286 RESULT: "HakiosEthernet: en1 is in the registry", en1 link up, session UP, but still NO DHCP from configd and
  no configd message about en1 (configd starts at boot; en1 appears minutes later, after the PDN). Next: use the
  boot-time command runner that prints "net_test: ..." and "$ /bin/ps -A" in the sweetlog to run
  `ifconfig en1`, `scutil --nwi`, `scutil` show State:/Network/Interface and Setup:/Network/Service, to see whether
  configd made a service for en1. Fallbacks: register en1 in IOKit at boot (before the PDN, link down), or set the
  address/route/DNS without configd.
- k287 (k286 kernel, root changed; root backup ~/ios27/root26-darwin.apfs.pre-k287, rc.jobs.pre-k287): rc.jobs runs
  `net_test wait 150 show dhcp en1 waitaddr en1 120 show store State:/Network/ reach/resolve/fetch www.apple.com`
  in the background: configd's IPConfiguration makes a service for en1 and runs DHCP (hakios's QEMU en0 recipe).
- k287 RESULT 2026-12-14: MOBILE DATA WORKS ON iOS. `net_test dhcp en1` made configd's service: DHCP offer+ack,
  address in 2.8 s, reach www.apple.com reachable, resolve 0.7 s, fetch https://www.apple.com/library/test/success.html
  status 200 in 3.9 s; Apple TV loaded (user), the clock set itself. ~41 MB down (~0.5 MB/s at peak, basement).
  Then the UL stopped: UL ch0 0xf001f8 (rd 240 words, 504 waiting = ring full), TX dropped from then on.
- k288: before each send the UL/DL L2 status acknowledged too (k284 did; k285-k287 did not), a UL stall watchdog
  (UL ch0 unchanged with packets waiting for 400 polls -> registers said, status/IP busy/CG_EN/ARB0 kicked),
  256 PIT entries per poll. Same root as k287.
- k288 RESULT: data worked ~4 min (fetch 200, 7 MB), then the UL stalled again (UL ch0 0x6c01f8; UL dbg STA2
  bit 11 = 0: the UL engine not idle, stuck mid-packet; ARB0 0, IP busy mask 0, CG_EN 0x7f); kicking (status, IP
  busy, CG_EN, ARB0) did not move it. Apps "load but never finish" (user). Stall points differ (DRB 54 vs 120).
- k289: UL packets sent at their IP total length (the stack pads short frames to 60 bytes: a 40-byte TCP ACK went
  with 6 padding bytes; suspect the modem's UL engine hangs on packet_len != IP length); the stuck DRB pair and its IP
  version/length/protocol/fragment field are logged at a stall (no addresses).
- k289 RESULT: NO UL stall this time (trimmed 0: padding was not it), but slow: ~7000 packets each way, ~3.7 MB down in
  several minutes; the fetch of apple.com's test page timed out (86 s) while resolve worked. RX/TX ratio ~0.8 (k287's
  fast minute: ~2). DL is the bottleneck now; no DPMAIF error seen. Signal (basement) unknown: no CSQ in the log.
  Next: log CSQ/CESQ every minute, DL debug/drop registers, and compare with Android's speed in the same spot.
- k290: STATUS BAR. Kernel: AT+COPS=3,0 once, then AT+CESQ / AT+COPS? / AT+CSQ every 10 s while no call is up;
  bars from RSRP (else CSQ), AcT -> StatusKit STStatusBarDataCellularType (6 LTE, 10 5G; table from
  -[STUIStatusBarCellularItem _stringForCellularType:]); hw.cell.net = "<bars> <type> <operator>". SpringBoard:
  libhakios-netbar.dylib (device/xnu27-userland/netbar.m) publishes an STStatusBarOverridesStatusDomain override
  (SpringBoard is entitled for "status-bar-overrides") with +[STStatusBarDataCellularEntry entryWithType:...]
  status 5, displayValue = bars. Root backup root26-darwin.apfs.pre-k290 / inject.conf.pre-k290.
- k290 RESULT: STATUS BAR WORKS (user: bars rise and change outside); LAPIS NET 1-4 bars, AcT 13 (EN-DC) -> 5G,
  AcT 7 -> LTE; netbar published each change. Data: ~29 MB at ~1.9 MB/s in the first ~3 min, then 6-60 KB/s for
  7 min at 3-4 bars, no UL stall, no drops: not the signal.
- k291: diagnostics: "LAPIS DPMAIF 10s" line (RX/TX packets, KB/s, PIT wr/rd, BAT rd/wr, DL/UL L2, UL ch0, DL dbg);
  rc.jobs: two net_test fetches of a 12.5 MB file (90 s and 120 s after the first fetch). Root backup *.pre-k291.
- k291 RESULT: weak signal this run (1-2 bars, RSRP ~-115): 1-6 KB/s; both 12.5 MB fetches timed out. UL stall
  again (TX 3427) right after a 5G -> LTE change under load (98 KB/s): UL ch0 rd stuck at 0x194, stuck DRB 202 a
  normal 64-byte TCP packet; ARB0 0, AP IP busy 1. No DRB-add timeouts in any run; sends are serialized (cell_lock).
- k292: sends as Android: no per-send ARB0 |= 0xf0f / CG_EN / IP busy mask / status-ack writes (ARB0 is modem-cleared
  on Android, we kept re-setting it), Android's clear_ip_busy, and the add's not-ready waited out after the write.
  After a stall the old writes come back (dp_tx_kicks). 10 s line also says ARB0 and AP IP busy.
- k292 RESULT: without the per-send writes the first sends got UL L2 0x8401 (MD not ready + PWR not ready, q0) and
  nothing left until the watchdog put the writes back: they ARE needed. Then at 3-4 bars ~2 MB/s (15876 packets in
  10 s), and the UL stalled for good at TX 25274, rd 240 words (DRB 120) exactly as k287. Speed fetches timed out after.
- k293: per-send writes back by default; at each stall the next send re-initialises txq0 (ARB0 q0 rdy/arb off, idle
  wait, DRB size/base again, SRAM sync pd_misc 0x90, status/IP busy ack, rdy/arb on) and takes our write index from
  the HW read index + count. Logged "UL re-init N: UL ch0 before -> after, dbg, idle".
- CALL UPLINK report (user, on k292): outgoing call connected, the other side did NOT hear the user. k292 log: mic
  peaks normal in the call (MON 0xc), routes "mode 4 mic->modem 0x10000 0x20000" and SPH messages exactly as k285;
  no mute; the user switched to the speaker before the answer (whole call on speaker); network fell back to 3G
  (AcT 6) during the call (CSFB). The UL DPMAIF was already stalled (data only, voice is the PCM path). Next: an
  earpiece-only call to split "speaker/AEC" from "uplink broken".
- k293 RESULT (user): first boot stuck on "3G" (status bar type 4 = COPS AcT 2-6), data felt dead; user restarted
  iOS. The pulled log is the SECOND boot only: the modem ASSERTED 2.3 s into its boot ("[EX Early Stage] Assert
  fail: mcu/service/hif/ncccisrv/ccci_shm_bm/src/ccci_shm_bm.c 615", D2H_EXCEPTION_INIT, RCHNUM 0x10000) after 114
  FS ops (615 normally): no AT answers at all, no APN, no data. New assert (never seen before): likely the restart
  from iOS (warm, CCCI shared memory left from the last run). The first boot's log was overwritten: k293's UL
  re-init not exercised. Next: cold path (Android, then flash again), one iOS boot; consider zeroing the CCCI shm
  region before the modem boots.
- k293 RESULT (cold boot; Android showed 5G): data again slow at 1-2 bars, then the UL stalled at TX 2304 (rd 8 words,
  DRB 4); the txq0 re-init did NOTHING: the engine never went idle, UL ch0 unchanged after rewriting size/base +
  SRAM sync (the HW read/count live elsewhere). Earpiece-only call (volume lowered to 13): the far side STILL did
  not hear the user: not the speaker/AEC. Since k252 (both ways OK) the call path is unchanged; what is new is the
  data bearer + DPMAIF (stalled during both failed calls).
- k294 (call test): lapisdata=0 boot-arg (data_q = DATA_STEPS: no MIPC data call, no DPMAIF), lapismodem_state=44,
  lapiscall_rcv_db=16 (earpiece 10 dB quieter). If the far side hears the user, data breaks the voice uplink.
- k294 RESULT: the far side HEARD the user (3 calls, earpiece, level -42 dB at volume 13). Same mic path/peaks as
  k293b. So the data bearer / DPMAIF (UL stalled in k292/k293b) breaks the voice uplink, not the audio path.
- k295 (lapismodem_state=45, rcv_db 16): k291 data, the k293 txq0 re-init off, and no data sends while
  lapis_call_audio (LAPIS DPMAIF "a call: data sends held" / "the call ended"). Voice up OK = our UL traffic/stall
  is what kills it; still broken = the bearer itself (then: deactivate the PDN for the call).
- k295 RESULT: no data at all: the modem registered late (0 bars until after 60 s), AT+CGDCONT? came back with no
  APN, and the data bring-up stopped for good ("no APN from CGDCONT: stopping"); en1 never appeared. Calls untested.
- k296: same as k295, but a missing APN restarts the data steps after 20 s (up to 30 tries; lapisdata=0 still off).
- k296 RESULT: data came up (en1 address in 4 s, apple.com 200), ~28-47 KB/s at 1-3 bars, then the UL stalled at
  DRB 116 (52-byte TCP, UL ch0 0xe801f8, ARB0 0, UL L2 0) right after a 5G (AcT 13) -> LTE (AcT 7) change, as in
  k291. The CALL WORKED with data on: the far side heard the user (data sends held during the call; the UL was
  already stalled). So voice uplink fix = no data sends in a call. Open: the UL stall at a 5G<->LTE change. Android
  (eccci/hif/ccci_dpmaif_drv_v3.c ~660-690, 800-820) only masks MD_PWR_NOTREADY and handles QDONE; no resume
  message found yet. Next idea: full DPMAIF stop/start + PDN re-activation when the UL is stuck.
- k297: k296 + at a UL stall (watchdog, ~1 s unchanged with packets waiting) the next send moves to the next txq
  whose ring is empty (all four set up in dp_start; add reg pd_ul 0xb0+4q, state ul_sram 0xe0+4q, DRB ring +0x800*q;
  q1/q3 TX slots at 0x3c0000). Log: "UL stall N on txqA (...): sending on txqB now". If data keeps flowing after a
  5G<->LTE change, the stall is per queue.
- k297 RESULT: up to ~3 MB/s (LTE, 3 bars), then txq0 stalled (40-byte TCP, ~8 s after a 5G -> LTE change); txq1,
  txq2, txq3 each took packets and NEVER read one (read index 0): the whole UL engine is stuck, not one queue. No
  MIPC/RPC/+EIF from the modem at the stall. Android itself force-asserts the modem when a txq stays blocked
  (dpmaif_stop: MD_FORCE_ASSERT_BY_AP_Q0_BLOCKED). User: ringtones give no sound, Voice Memos plays fine.
- k298: at the 2nd stall event: arbitration off, Android's drv3_hw_reset_v1 (mt6878 DT hw-reset-ver 1: infra_ao
  0x208 bit 15 off, infracfg 0x1020e000+0xF50 bit 22, infra_ao 0x130/0x134 bit 0, 0xF54 bit 22), dp_start again;
  the four DPMAIF pages compared before/after (what the modem had written). At most 3 resets per boot.
- k298 RESULT (log uploaded by the user; good signal, 4 bars, -83..-85 dBm): NO UL stall the whole run (~7 min of
  data), so the hw reset never ran (untested). Peaks 8078 KB/s and 7170 KB/s: two 100 MB downloads in ~15 s each.
  An incoming call (answered on screen, 54 s) and an outgoing one (24 s) with data held; data resumed after both.
  The stalls so far came at weak signal / 5G<->LTE changes.
- Speaker (k299, sent as gz for Termux): k298 log: ringtone previews DID reach the speaker (6 s / 9 s "playing",
  with Actuator haptics) yet the user heard nothing -> maybe silent samples (ringer volume / silent mode); and the
  feeder filled ~45000 silent frames into a 36 s stretch (HAL writes 1024 frames per ~21 ms, ring 2016 frames):
  gaps = buzz. k299 lapis_sound.c: 2048 frames held before playing and after any gap (lapissound_prebuf), gaps
  counted, Darwin's per-channel peak logged per stretch.
- RINGTONES: the iosroot system image (image-tree-full, k148) had no /Library/Ringtones (85 m4r, 44 MB; only
  ToneLibrary's AlertTones/AlarmWakeUp were there) -> ringtone picks revert, calls ring silently. k300 root patch
  (artifacts/.root-k300, k300ring.blocks 141 MB + .runs, 11 runs vs system27-k148.apfs; built with
  lapis27_mkapfs_keep.py from system27-full + drops locationd/Ringtones; test-applied to a k148 copy = identical
  to ~/ios27/system27-k300.apfs). Applied on the phone with tools/lapis27_root_patch.sh apply k300ring.
- k300 ringtone patch APPLIED by the user from Termux 2026-12-14 (11 old runs, sha 1624ef8d... ok). Phone's iosroot now = ~/ios27/system27-k300.apfs (base for future root patches).
- k299 RESULT: ringtones play (k300 root patch), but every sound cuts at its start: each stretch had ~6 gaps and
  "17 HAL writes >30 ms apart" whatever its length; the HAL's first cycle says master 500 ticks/frame (its 24 MHz
  guess; lapis is 13 MHz = 270.833) until our first zero timestamp, which came every 16384 frames -> half speed for
  the first ~0.7 s. User: call audio bad both ways; logs: mic at ~-45 dBFS peaks into the modem.
- k300 (artifacts/.modem-k300, sent gz): HakiosAudio with TIMESTAMP_PERIOD 2048 (root26-darwin.apfs rebuilt; backups
  ~/ios27/root26-darwin.apfs.pre-k300, ~/ios27/HakiosAudio.pre-k300; source = components/audio/audio_plugin.c +
  device/xnu27-userland/audio_plugin_lapis.patch + that define); kernel sends the uplink digital gain like Android's
  SpeechDriverNormal::SetUplinkGain (mailbox 0x2f01, 0.25 dB units), lapiscall_ul_db default +18.
- User (2026-12-14): earpiece in calls has strong echo and a lot of hiss/noise. Ideas: modem DL gain cut to -42 dB with amp at full gain (hiss stays, signal drops: fix = lower amp gain, modem near 0 dB; TFA9865 gain reg unknown); no speech enhancement params sent; CS AMR-NB. Need: own-voice vs far-voice echo, hiss constant or not, speaker vs earpiece.
- k300 RESULT: sound start FIXED (HAL writes: 0 gaps over 30 ms, was 17; ringtones fine). Data: UL stall at TX 2151
  (LTE, 3-4 bars; UL L2 0x8001 = PWR_NOTRDY q0 just before), the k298 hw reset ran (UL NOT idle before it), DPMAIF
  came back (RX 713 KB/s), then the MODEM ASSERTED: [EX Early Stage] mcu/driver/dpcopro/src/lhif_dev_data.c 1519
  -> no calls. The AP-side reset breaks the modem's LHIF state: never with the modem up.
- k301: reset off by default (lapisdp_reset=N); otherwise k300.
- k301 RESULT: data stalled again (no reset now, modem stayed up); call: echo both ways (far side hears itself),
  hiss, mic quiet and "far away". Mic peaks ~5000 of 32768 at the AFE; 0x2f01 sent with no visible effect.
  Android's call: the ADSP "call_final" task + TFA "voice" profile; PGA1/PGA2 volume 2 (codec 0x2509 d2, 0x250b 52;
  recording uses 1); MISO/DMIC swaps are the same as recording. Our SPH_ON says opendsp 0 but we never turned the
  modem's enhancement on: SpeechDriverNormal::SetSpeechEnhancementMask = mailbox 0x2f2c (p16 wrapper, 0x17 = all),
  SetSpeechEnhancement = 0x2f23 (p16 bool).
- k302: 0x2f2c 0x17 + 0x2f23 1 before SPH_ON (lapiscall_enh=0 to skip); call codec PGA 2.
- k303: k302 kernel + libhakios-cell.dylib whose route picks make new TURoute objects (the same mutated objects made an equal dictionary: the call screen never saw Speaker picked, so it could not go back to the earpiece). Backups ~/ios27/*.pre-k303.
- k303 RESULT: mic louder (still wants more), earpiece still echo + some hiss, Speaker still stuck: every tap said
  "picked Speaker" and "the state controller not told (no handler)". The modem acked 0x2f23 (0xaf23).
- k304: cellui calls CSDRouteController's routesDidChangeHandler (dict) and pickedRouteDidChangeHandler (TURoute)
  with the new routes, on its queue, only if the block signature matches; call PGA 3; lapiscall_ul_db 24.
- Speech parameters (Android, audio.primary.mt6878.so): SpeechDriverNormal::parseSpeechParam -> SpeechParserGen95
  (libspeechparser_vendor.so getParamBuffer, from /vendor/etc/audio_param/Speech*.xml) -> writeAllSpeechParameters
  ToModem -> SpeechShareMemGen95 -> SpeechExtMemUSIP::writeSphParamToShareMemory: /dev/usip (ioctl 0xc00844f0 =
  size, mmap >= 0x30000) = MD_USIP_SHARE_MEMORY, MD 0x4a500000 len 0x60000 (runtime data feature 31) = AP
  0x8a500000. Format: 0..0x20 = 0x0a, [0xc20] = 0xc28, [0xc24] = 0x4000, 0x2ffe0..0x30000 = 0x0a; parameter region
  offset 0x4000 size 0xbfe0, write index kept by the HAL (mixer control), reset to 0 when the blob does not fit.
  sph_info (SPH_ON payload): [4] = share memory type 2, [5] = offset != 0 ? 1 : 2, [0x14] u32 offset in the region,
  [0x18] u32 length. (ccci_raw_audio = MD 0x40036000 0xd000 is the AP/MD data rings, not the parameters.)
- tools/lapis_usip/usipdump (static aarch64) + usip_get.sh: copy the blob from Android right after a call.
- usip.bin from Android after a call: the parameter region (0x4000..0x2ffe0) is all 0xff: Android never gives the
  modem speech parameters here (the ADSP call_final task does the enhancement). Header 0xc20 = 0xc28, 0x4000.
  The modem's speech version for the parser = u16 at ccci_raw_audio +0x78 (SpeechExtMemCCCI::getMdVersion).
- tools/lapis_usip/sphgen (bionic, no NDK; build_sphgen.sh) + sph_get.sh: runs libspeechparser_vendor.so
  getParamBuffer(NULL, attr, buf) (attr: in/out device vectors, idxVolume 0x30, scenario 0x34, feature 0x38, tty
  0x3c, ...; buf {memorySize, dataSize, addr}) after setKeyValuePair("SPEECH_PARSER_SET_PARAM,MDVERSION=<v>") for
  earpiece/speaker, volume 0..6.
- sph run 1: library loads; getParamBuffer -1 = version mismatch (gMD_version>>12 and >>8&15 must equal the XML SPH_PARAM_VERSION 3.0, AudioParamOptions_vext.xml): MDVERSION=0x3000. The blob it builds is 0xc000 bytes with a header at 0xc00 (0x000b0001, 0x1010...).
- sph run 2: segfault: setKeyValuePair takes its buffer in x1 (x0 unused) like getParamBuffer; fixed, printf -> dprintf(1).
- sph run 3: 14 blobs of 0xc000 (header at 0xc00: 01000b00 1010...; volume only changes bytes 0xc0a/0xc0e; earpiece
  vs speaker differ in ~1200 bytes; last data at 0xbea1). Kept in ~/ios27/sph_param (vendor data, not in git).
  Android's in-call output change = updateSpeechParam: parse again, configSpeechInfo, sendPayload(0x2f7b, 0x19, info).
- k305: lapis_sph_param.h (mk_sph_header.py, build tree only) -> USIP +0x4000 (only if [0xc20]/[0xc24] = 0xc28/0x4000),
  SPH_ON info [4]=2 [5]=2 [0x14]=0 [0x18]=0xbeb0; on a speaker/earpiece change the other blob + 0x2f7b.
- k305 RESULT: the modem took the parameters (0xaf20/0xaf7b acks, no assert) but the echo stayed; Speaker still
  stuck: "k304: no route controller seen" (picks come through the state controller's path). A stray 0x2f7b went
  before call 2's SPH_ON (sph_param_spk kept from call 1).
- k306: cellui keeps the CSDRouteController from routesByUniqueIdentifier / updateStateWithCalls:; mics per call
  (call 1 both = mode 4, call 2 ch1 only, call 3 ch2 only, repeating; lapiscall_echo=N fixes it); sph_param_spk
  reset at each call.
- k306 RESULT (user): call 3 (mic channel 2 only, mode 2) clearest voice and least echo. Speaker: every press is
  "picked Speaker"; routesDidChangeHandler's signature is v8@?0 (no argument), pickedRouteDidChangeHandler called.
- k307: mode 2 for every call (lapiscall_echo=-1 cycles again); cellui: a Speaker pick while on the speaker = back to
  the earpiece (reset per call), routesDidChangeHandler called with no argument.
- k307 RESULT (user): the speaker button WORKS both ways; the far end still hears some echo (less).
- k308: the amps had run at power-on defaults under iOS (tfa98xx.cnt's device list never written); lapis_sound.c now
  writes the 39-bitfield list + the profiles' common part (0x0203=8, 0x0256=0x61, 0x2030=0) on both amps at every
  play start, dumping the regs before/after once (lapisamp_init=0 = off). For the earpiece hiss.
- k308 RESULT (user): no change (hiss stays); the setup was written (dumps before/after differ), speaker still fine.
  Reg 0x52 = 0x1400 both before and after (AMPGAIN 0x5257 in TFA987x maps = 0xa0).
- k309: earpiece amp (6-0034) gain per call: 0xa0 / 0x80 / 0x60 (lapisear_gain=N fixes it), restored after the
  call: amp noise (falls with the gain) or signal noise (falls with the voice)?
- k309 RESULT (user): the buzz in all three calls (reg 0x52 writes took: 0x1400 -> 0x1000 / 0xc00); the user had
  also turned the call volume down to 56 (-29 dB) in call 1. So the buzz does not follow the modem's DL level nor
  (if 0x52 is the gain) the amp gain.
- k310: gain back to 0xa0; 10-20 s after each answer mode 3 (speakers' feed from the modem cut, mic ch2 kept), then
  back: buzz in the silence = amp / I2S, gone = in the call signal (lapisbuzz_test=0 off).
- k310 RESULT (user): the buzz went away while the modem's sound was cut: it is IN the call signal (modem DL / PCM
  link), not the amp.
- Android's call (capture 2026-12-13): PCM_1_PB_CH4/CH5 <- DL_24CH ch1/2 (0x2da4/0x2dc4 bits 22/23) = the modem's
  echo reference (what the amps play); we never fed it. MON 0xc8: Android 0x8, ours 0xc.
- k311: PCM_1_CAP_CH1 also to PCM_1_PB_CH4/CH5 (CONN105_4 0x2db0 / CONN106_4 0x2dd0 bit 4) with the speakers' feed
  (lapiscall_ref=0 off); buzz test off.
- k311 RESULT (user): ECHO GONE (the far end no longer hears itself) - the echo reference on PCM_1_PB_CH4/5 fixed
  it. The buzz comes only with the other side's voice, earpiece and speaker alike. Speaker button dead again: no
  pick reached callservicesd; from call 2 iOS's own route list was one real route ("Speaker", picked).
- k312: cellui returns our two routes always (route controller, state controller list and update); SPH_ON (and
  0x2f7b) info[2] speech rate per call: 48 kHz (3) / 16 kHz (1) / 8 kHz (0, as before); lapissph_rate=N.
- k312 RESULT (user): call 1 (speech rate enum 3 = 48 kHz) CLEAR, NO BUZZ - the PCM link runs at 48 kHz and the
  modem must be told so (enum 0 = 8 kHz gave the buzz on the voice). Speaker button works both ways again (our two
  routes always).
- k313: 48 kHz always (lapissph_rate=-1 cycles). Call audio state: mic 2 only, echo reference on PCM_1_PB_CH4/5,
  Android's speech params in USIP, 48 kHz rate, earpiece/speaker toggle.
- k314: (1) UL stall recovery without touching the AP hardware: at the 2nd stall event MIPC DATA_DEACT_CALL_REQ
  0x0203 (libmipc mipcIdToString table: 0x0201 ACT_REQ, 0x0202 ACT_CNF, 0x0203 DEACT_REQ, 0x0204 DEACT_CNF; TLVs
  from libmtkmipc-ril RmmDcEventHandler::deactivateDataCall: 0x0101 u8 call id (ACT_CNF TLV 0x0100, 0 here),
  0x0102 u8 cause), 1 s later the data steps again from DATA_SET_CONFIG; en1 told the new session; at most 6 a boot
  (lapisdp_pdn=N). (2) calls alternate: odd = mic 2 alone, even = mode 6, both mics in Android's call order
  (PCM_1_PB_CH1 <- our CH2, CH2 <- our CH1; Android's call swaps MISO0/1 against its recording).
- k314 RESULT: calls with mic 2 alone and with both mics (mode 6): no echo either way; the user keeps both -> k315
  default mode 6. The data call off/on WORKS on the modem side (DEACT -> +EIF ifdown, ACT -> new interface 202 /
  301 / 402, new address, en1 updated) but the AP UL engine stays stuck at the same read index (UL ch0 0xec01f8,
  stuck at DRB 118; UL L2 0, UL dbg ..f0 0x8400a2 0xec) through 4 cycles: the stall is in the DPMAIF UL hardware, not
  the modem's PDN state. Stall DRB positions across k291-k314 are random (0..234), always a small TCP packet
  (40-80 B, DF) under load. k315: lapisdp_pdn default 0.
- Stall analysis (k315): Android writes ARB0 (UL rdy bit q, arb bit q+8) once in drv3_txq_hw_init and never again;
  ccmni sends never touch it. Ours re-set ARB0 |= 0xf0f before every send (k293-k314, needed in some form since
  k292: without all six per-send writes the first sends got 0x8401), while ARB0 reads 0 in every log (the modem
  clears it). At the stall UL dbg STA2 bit 11 = 0 (engine not idle). Hypothesis: forcing the UL on after the modem
  stopped it wedges the engine.
- k315: per-send writes as a bitmask lapisdp_kick (1 ARB0, 2 AP IP busy clear, 4 IP busy mask 0, 8 CG_EN, 16 UL
  status ack, 32 DL status ack), default 0x3e = all but ARB0 (the watchdog still writes all at a stall); both mics
  (mode 6) default; PDN cycle off.
- k315 RESULT (user): data did not work at all. Log: without the per-send ARB0 write the UL read index stops after
  every few packets (UL stall 1..8+ within a minute, stuck on DRB 0/2/4/8/12/16/248/252, mostly DNS/UDP); each
  watchdog kick (which writes ARB0) lets one batch out. So the modem clears ARB0 after almost every send and needs it
  set again: Android's normal path never does that, so on Android the modem's side does not drop like that.
  Reading: the modem's UL side goes to sleep (status 0x8421 MD not ready + MD power not ready on every send since
  k274) and our ARB0 write is what re-arms it; a sleep/wake race is the likely stall cause.
- k316: ARB0 per-send write back (lapisdp_kick 0x3f); AT+ESLP=0 (modem sleep off) at t=4200 right after radio on
  (lapismodem_sleep=1 skips it). If the stalls go, the cause is the modem's sleep/wake on UL.
- k316 RESULT (user): still stalls. AT+ESLP=0 answered; UL status still 0x8421 (MD/PWR not ready) on sends, so the
  modem's sleep setting is not it. Up to 6 MB/s DL before the stall (TX 50750), stuck DRB 128 (a normal 40-byte TCP
  ACK). At every real stall pd_ul STA2 (0x88) = 0x210013f0 (bit 11 = 0: engine busy) and STA3 0x8400a2 (same in
  k312/k314/k316); in k315's ARB0-off pauses STA2 = 0x01001bf0 (idle), STA3 differs.
- Difference found: Android's drv3_isr0 masks MD_PWR_NOTRDY (ao_ul TIMSR0 0x88, bits 15-19) the first time it fires
  and unmasks it only on a queue-done; we poll (no ISR), so it stayed unmasked and pending between sends.
- k317: MD_PWR_NOTRDY masked at start and at each stall kick (lapisdp_pwrmask=0 = k316); the per-send ARB0 write
  only when ARB0 q0 is off, counted ("ARB0 re-armed N" and the UL mask on the 10 s line).
- k317 RESULT: UL mask took (0xffff0) but ARB0 was still off at 612 of ~1084 sends, and the UL stalled for good at TX
  1084 (DRB 124, a 72-byte UDP packet), same STA2 0x210013f0 / STA3 0x8400a2. So MD_PWR_NOTRDY masking is not it.
- Found: DT dpmaif clocks = ifrao 0x0a (dpmaif_main), 0x05, 0x0c (dpmaif_26m); ifrao index 5 = ifrao_cldmabclk
  (CG2 sta 0x100010ac bit 3, clr 0xa8) = "infra-dpmaif-blk-clk". We never opened it.
- k318: cldma bclk opened at DPMAIF start (lapisdp_blkclk=0 = k317), CG2 said before/after and at stalls with UL dbg
  0x80-0xa4; AT+ESLP=0 off again by default (lapismodem_sleep=0 brings it back); PWR_NOTRDY mask kept.
- k318 RESULT (user: "data seems fixed"): 12 min of data, 115737 packets out / 186553 in, up to ~4.7 MB/s, NO UL stall.
  But the cldma bclk was already on (CG2 0), so k318 changed nothing in the data path vs k317 except AT+ESLP=0 off
  again; signal was good (4 bars, -81 dBm). Not proven fixed: watch for stalls in the next runs (weak signal,
  5G<->LTE).
- k319: radio schedule moved up to 2 s after "+EIND: 128" (modem AT ready; k318 saw it ~15 s before the 30 s mark):
  tt = t + shift for SIM commands/radio on/polls; COPS? every 2 s until an operator is known; data steps start as
  soon as an operator is known (tt >= 4300, 3 s after radio on) instead of tt 6000. lapismodem_fast=0: old times.
- k319 RESULT (user: modem "almost falls / did not work"): the shift worked (+EIND at ~15 s, CMEE/EFUN=0/SIM queries
  from ~16 s, all answered), but right after AT+CRC=1 (~19 s) the modem went silent for good: no AT echo, no FS
  requests, no RX on any queue; no exception logged. In k318 (SIM commands at ~30 s) the modem was fine. The modem is
  still busy (NVRAM writes) after +EIND; early AT is not safe.
- k320: radio schedule back to the old times (lapismodem_fast=1 = k319); kept: COPS? every 2 s until an operator,
  data steps as soon as registered (tt >= 4300) instead of 60 s.
- k320 RESULT (user: modem OK, data came up then stuck soon): data UP ~11 s after radio on (registration gate works).
  After ~20 s at 5.3 MB/s DL the DL stopped first: DL L2 0x8 (PITCNT_LEN_ERR), RX +0, PIT wr = rd 228, then the UL
  stalled (DRB 140, normal 40-byte ACK; ARB0 0xf0f). UL dbg 0x94/0x98/0x9c = the DRB address and words it read.
  Earlier stalls had no DL error (DL kept flowing), so this is a second failure, at high DL rate.
- Difference found: v3 PIT entries carry pit_seq (word 3 bits 0-7; 0..0xfe without LRO); Android reads an entry only
  when the seq matches (dpmaif_rxq_check_pit_seq), else error. We never checked.
- k321: PIT seq checked (lapisdp_pitseq=0 = k320): mismatch -> stop and re-read next poll; same entry ~1 s -> take
  its seq (said). Waits counted on the 10 s line.
- k321 RESULT (user: data came up, then stopped): UL stall after only TX 388 at low rate (DRB 12, a 40-byte ACK),
  same STA2 0x210013f0 / STA3 0x8400a2; PIT seq waits 0 (no stale PIT seen). DL fine.
- Android live state (phone on USB, /proc/ccci_dump + dmesg, read only): dpmaif-txq "[2048]": every txq has a 2048-DRB
  ring; txq0 and txq1 both used (TCP ACKs on txq1, NET_ACK_TXQ_INDEX), w/r/rel e.g. (845,845,845)(1048,1048,1048).
  Reserved memory: md_mem_usage blocks are 0xd0000000+0x3510000, 0xd3600000+0x250000, 0xd4000000+0x6ff0000,
  0xed780000+0x880000; 0xdaff0000-0xed77ffff is Android System RAM, so our 0xe8000000 is not modem memory.
- k322: DRB rings 2048 x 8 B per txq at 0x10000 (+0x4000 per txq), TX slots stay 128 per txq (slot = (DRB/2) % 128,
  at most 504 words queued).
- k322 RESULT: 2048-DRB rings: UL stall again at TX 2302 (DRB 256, a 52-byte ACK), same STA2/STA3. Ring size is not it.
- k323: TCP pure ACKs (ACK flag, no SYN/FIN/RST, no payload) on txq1 as Android's ccmni ACK queue, each txq with its
  own write index (lapisdp_ackq=0 = k322); the stall watchdog watches txq0 and txq1 and says which.
- k323 RESULT: ACKs on txq1 worked (4385 ACKs) until txq1 wedged at DRB 1826 (40-byte ACK); txq0 then stopped too
  (DRB 920). STA2 0x210023f0 (bits 12-13 = the queue being served: 1 = q0, 2 = q1), STA4 = that queue's read index:
  the whole UL engine wedges mid-packet, on any queue.
- Pattern across k315-k323: the engine wedges BUSY (STA2 bit 11 = 0) only in builds that re-arm ARB0; in k315 (no
  re-arm) every pause was IDLE (0x01001bf0) waiting for ARB0.
- k324: ARB0 re-armed only when the engine is idle (pd_ul+0x88 bit 11, spin up to 2000 reads), from the send, the
  receive poll (packets waiting, queue off) and the stall kick; waits and "left busy" counted (lapisdp_arbidle=0 = k323).
- k324 RESULT: much longer: 20702 sends, up to 1.3 MB/s for minutes (k323: 4571). Then txq1 wedged (DRB 1082, 52-byte
  ACK); txq0 had already frozen ~10 s before (read index 0x8ac in the last 10 s line): under load the engine was
  always busy on txq1, so txq0 was never re-armed. The 10 s line gets cut near 400 chars (counters lost).
- k325: ARB0 re-armed per queue (rdy q | arb q+8, not 0xf0f), skipped only while the engine is serving that queue
  (STA2 bits 12-13 = q+1 and bit 11 = 0); counters on their own line.
- k325 RESULT: deadlock at TX 3352: txq1 stuck with ARB0 0x101 (q1 off), STA2 0x211123f1 "serving q1, busy" and we
  waited for idle (6380 "left busy"). So "busy" in STA2 = the engine waiting MID-PACKET on the queue whose ARB was
  cleared; the k324/k325 idle theory was wrong. k324's stall was the same (its kick also waited for idle).
- k326: per-queue re-arm at once (no idle wait), all kicks too; at each stall ARB0 before / right after / 1 ms after
  the re-arm, to see whether the HW/modem clears it again immediately (MD not ready) or it stays on and the engine
  still does not move.
- k326 RESULT: stall at TX 1025 (txq1, DRB 1150, 40-byte ACK). The re-arm STAYS on (ARB0 0 -> 0x303, still 0x303
  1 ms later) and the engine still does not move; STA2 0x210023f0 -> 0x212223f3 -> 0x213323f3 (bits 0-1 and a
  counter in bits 16-23 change per kick). So the modem does not refuse: the UL engine itself is wedged mid-packet.
- Checked again vs Android's dpmaif_tx_send_skb: DRB msg/pd bitfields, DTYP values, wmb + add_wcnt all match.
- Untested difference: Android acks only the UL status bits that are NOT masked (drv3_isr0: L2TISAR0 &= ~L2TIMR0);
  we wrote 0xffffffff before every send (clearing masked MD_NOTRDY/PWR_NOTRDY/EMPTY).
- k327: per-send UL ack = status & ~mask (ao_ul+0x80) (lapisdp_ackall=1 = k326); DL ack unchanged.
- k327 RESULT: best run of the k32x tests: 31627 sends, DL up to 2.38 MB/s for ~40 s of heavy load, then txq1 wedged
  (DRB 318, 68-byte TCP) and txq0 (DRB 1242) right after; same STA2/STA3; re-arm stays on, the engine does not move.
  With Android-exact acks UL L2 keeps 0x8461/0x8462/0x8c62 (MD_NOTRDY + PWR_NOTRDY latched, masked): the modem's UL
  side still reports not ready on every send. The stall looks random per packet (~1 in 20k-100k sends: k318 115k,
  k324 20k, k327 31k, k326 1k); no AP-side change so far removed it.
- Options left: (a) recovery = restart the modem when the UL wedges (the k298 AP-side reset alone made the modem
  assert in lhif_dev_data.c); (b) real interrupts as Android (DPMAIF IRQ in the GIC, tx-done timer 0.5 ms);
  (c) find why our modem's UL side sleeps between sends (MD_NOTRDY each send; not on Android).
- 2026-12-15 Android live dump while data works (echo dpmaif > /sys/kernel/ccci/mdsys/dump): UL status pd_misc+0x00
  0x560 = empty q0/q1 + MD_NOTRDY q0 (bit 10) + bit 8: MD not ready is NORMAL on Android too. pd_ul STA2 0x2a00
  (bit 11 idle), STA3 0x86f04. CG_EN pd_misc+0x68 = 2 on Android (the modem changes Android's 0x7f), ours was forced
  back to 0x7f before every send (kick bit 8) since k292.
- k328: per-send kick mask 0x37 (no CG_EN write; stall kicks still write it); CG_EN + STA2 on the 10 s line.
- k328 RESULT: stall at TX 23667 (txq1 DRB 238, 40-byte ACK; then txq0). CG_EN is NOT ours: it moves 0x7f <-> 2 by
  itself (2 once in the 10 s lines; with CG_EN 2 STA2 reads 0x2a00 exactly as Android's dump). Not the cause.
- Register diff ours (k328 dumps) vs Android live: pd_ul+0x14 NRL2_DPMAIF_UL_CHNL_ARB1 = 0x3f00 on Android, 0 on ours
  all the time (the AP source never writes it; the modem does on Android). Rest of pd_ul/pd_misc config matches.
- k329: ARB1 |= 0x3f00 before a send when not set (counted, first 4 said; lapisdp_arb1=0 = k328); ARB1 on the 10 s line.
- k329 RESULT: ARB1 stays 0x3f00 (low bits 1/3 come and go), still a stall at TX 23364 (txq1 DRB 1350). Not it.
- Stuck DRB positions k323-k329: 1826 920 1082 1110 1578 802 1150 1242 318 1778 238 1350 68: 10 of 13 are 2 mod 4
  = the packet's msg DRB 16 bytes into a 32-byte block. Theory: the UL engine fetches DRBs in 32-byte blocks and can
  catch a block whose second packet we had not written yet (it then works from a stale copy).
- k330: one packet = one 32-byte DRB block: msg + 3 payload DRBs (packet split in 3 pieces, like Android's frags),
  doorbell 8 words; a packet that would start mid-block goes as 2 DRBs (realigns); in-flight check +8;
  lapisdp_blk4=0 = k329.
- k330 RESULT: 4-DRB packets (frags) WORK on the modem (13421 sent that way, up to 1 MB/s), but the stall came anyway
  at TX 13406, now on a block start (txq1 DRB 1448, then txq0 DRB 720): the 32-byte block theory is wrong.
- Found: our Wi-Fi driver scans all the time (no known network in the lab: ~170-210 scans a run, 9 channels, ~1.3 s
  each). The last scan before "UL stall 1" (which fires ~1 s after the real stall): 560/82/32/8/29/6/5/70/47 log lines
  before (k322-k330); scans come every ~110 lines on average, so most stalls fall during or right after a scan.
  Wi-Fi scanning (conn_infra bus traffic from our driver) is the next suspect: test with Wi-Fi OFF in iOS.
- k330 with Wi-Fi OFF (user): Wi-Fi scans stopped before data use, the stall came anyway (txq1 DRB 1720, then txq0):
  Wi-Fi is not it. No link to the modem's FS/NVRAM writes either (last FS op 170-660 lines before each stall).
- Lead: Android's ccci votes DRAM bandwidth (md_spd_dvfs_fn.c mtk_ccci_qos_dram_update: icc-mdspd-bw ->
  dvfsrc@1c00f000 opp0/opp1) while data is fast; under iOS nobody votes, so the DRAM/vcore level may hop mid-transfer.
- k331: read-only DVFSRC probe: first 1 KB of 0x1c00f000 every 50 ms, changes in a ring; the changed words on the
  10 s line, the last 3 s of changes at stalls 1-3 (lapisdp_dvfsrc=0 off). Otherwise k330.
- k331 RESULT: stall at TX 6642 (txq1 DRB 1940). The DVFSRC probe saw NO change at all in 0x1c00f000+0..0x3ff (only
  +0 = 8, rest 0): that window tells nothing (level registers elsewhere or not readable): inconclusive.
- k332: DPMAIF memory moved to 0x130000000 (above 4 GB, as Android's 0x1_2fexxxxx; 0x40000000-0x13fffffff is unused
  under iOS after the shim, see lapis_camera.c k176), ext bits set in BAT/FRG entries (buffer_addr_ext) and payload DRBs
  (data_addr_ext, word0 bits 8-15); ring bases already carried bits 32-39. DVFSRC probe still on.
- k332 RESULT: memory above 4 GB WORKS (DRB payload 0x1_303cf000, ext 1; up to 609 KB/s) but stalled at TX 3916 (txq1
  DRB 1084, then txq0): placement is not it. User saw "Optimizing Siri..." in Settings: iOS's own asset setup, no
  sign in the logs that it matters for DPMAIF (only background traffic).
- k333: Android's UL ISR run from the en1 poll: IP busy cleared, status & ~mask acked, queue done -> its done bit
  masked and unmasked 0.5 ms later + MD_PWR_NOTRDY unmasked, else MD_PWR_NOTRDY -> masked (k317's permanent mask
  off: lapisdp_pwrmask 0); no per-send UL ack (kick mask 0x27). Counters on the 10 s line. lapisdp_isr=0 = k332.
- k333 RESULT: ISR emulation ran (970 queue-done events, 3 PWR_NOTRDY), still a stall at TX 2020 (txq1 DRB 1596).
- Never tested: Android's exact arbitration state (ARB0 0 = modem-cleared, never re-armed; ARB1 0x3f00). k315 had
  no re-arm but no ARB1 (one batch per kick); k329-k333 had ARB1 but still re-armed ARB0 per send.
- k334: per-send kick mask 0x26 (no ARB0); ARB1 |= 0x3f00 per send when not set; the stall watchdog still re-arms
  ARB0 (if data only moves on kicks, the log shows k315's pattern again).
- k334 RESULT: Android's arbitration state (ARB1 0x3f00, no ARB0 re-arm): the queue moves one batch per watchdog kick
  (as k315): after a batch the HW clears ARB0 with MD_NOTRDY (UL L2 0x400) and the engine sits IDLE (STA2 0x1001bf0).
  So on Android something else turns ARB0 back on (likely the modem's side). ARB1 alone is not it.
- Android's live dump has values we never looked at under iOS: AO MISC SRAM +0x00 2, +0x04 0x706ee, +0x30 0xff00ba,
  +0x34 0x105de (bus remap +0x0c..+0x28 identical to ours, checked); AO UL SRAM +0x90 0x1643, +0x94 0xa6f, +0xa0
  0x208dd2, +0xa4 0x1ffbc, +0xac 0x6c, +0xec 0x80000, +0xf4 0x0d3e09bc (= txq0/txq1 read indexes), +0xf8 8.
- k335: k333 sends (ARB0 per send) + those SRAM words read every 10 s and at stalls 1-2.
- k335 RESULT: stall at TX 13921 (txq1 DRB 1916). MD-side SRAM under iOS = Android's: misc_sram +0/+4/+30/+34 the same
  values (2, 0x706ee, 0xff00ba, 0x105de); ul_sram +0x90/+0x94 = per-txq packet counters, +0xa0/+0xa4 = per-txq byte
  counters, +0xf4 = txq0/txq1 write indexes (all moving normally). At the stall BOTH txqs' counters freeze (0x6b4 /
  0x9b9d) while their write indexes still grow: the whole UL engine stops, nothing on the MD side looks different.
- Summary k322-k335 (14 tests): ring size, ACK queue, ARB0 re-arm policy, status acks, CG_EN, ARB1, 32-byte DRB
  blocks, Wi-Fi, memory placement (<4 GB / >4 GB), Android ISR emulation: none removed the stall (1k-115k packets,
  random, under load). Left: modem-side cause (its UL re-arm on Android), real IRQs, or recovery (modem restart).
- k336: RECOVERY (user's choice after k335): 3 stall events -> md_restart_want; the modem loop (no call, no dial,
  no AT pending) breaks out, md_restart_prepare: en1 session down, DPMAIF off (dp_on/dp_cell 0, ARB0 off, idle
  waited), software state reset (DPMAIF indexes, AT/MIPC/data steps, net_* status); modem_power_cycle_and_boot
  accepts a running modem when restarting and, with the modem off, acks old CCIF channels + Android's
  drv3_hw_reset_v1; then the whole bring-up again (handshake, rings, SIM, radio, MIPC data, dp_start at PDN up,
  en1 up). dp_start maps once. lapis_dp_transmit refuses while DPMAIF is down. lapismodem_restart=N (3; 0 off).
- k336 RESULT: restart RAN at UL stall 3 (TX 3751): en1 down, DPMAIF off, modem powered off, CCIF acked, DPMAIF reset
  with the modem off (UL dbg 0x800 after), modem booted again in 100 ms, handshake OK, GPIO RPC answered... then the
  modem ASSERTED 15.8 s in: nccci ccci_error_code.c 168 "0x201 0x21 0x46" = our RPC reply on ch 0x21 with seq 0x46
  (our per-channel TX seqs kept counting from the first run; the new modem expects 0, and bit 31 = assert on error).
  So a running modem CAN be restarted in place (no image reload needed for it to boot).
- k337: md_seqs_reset() (rpc/at/mipc/sph/fs seqs = 0) in md_restart_prepare; at_seq moved to file scope.
- k337 RESULT: MODEM RESTART WORKS. Restart 1 (stall at TX 527) and restart 2 (TX 6102): modem off/on, SIM, radio,
  PDN, DPMAIF, en1 UP again each time, ~1 min each, no assert. After restart 2 the UL wedged again within ~65 packets;
  restart 3: boot status 0x5443000c for the whole 1 s (never F1): modem not booted, data gone until reboot.
- k338: restart cap 10; when restarting, boot waited 3 s, and a failed boot gets up to 3 more power cycles (2 s apart).
- User 2026-12-15: restarts are not a fix: back to finding the stall's cause by comparing the whole data path with
  Android. md_restart_max default 0 (code kept, lapismodem_restart=N).
- Review vs Android source (ccci_dpmaif_com.c dpmaif_txq_set_skb_data_to_drb, drv_com ccci_drv_ul_add_wcnt,
  drv_v3 txq_hw_init/common_hw_init/ul_get_rdidx_6985): DRB msg/pd bit layout identical (msg word1 count_l=0 unless
  skb->mark&UIDMASK -> 0x1000, channel bits 16-23, ipv4/l4 csum-offload bits 28/29 only for CHECKSUM_PARTIAL);
  doorbell = wait bit31 clear, write wcnt|bit31, wait clear (same); mt6878 reads UL rd idx at ao_ul_sram+0xe0 (same);
  txq init = size, base, rdy, arb (same). Android DRB rings in nocache reserved mem (alloc 0x40000000-0x130000000),
  PIT in cacheable reserved mem, UL payload = dma_map_single'd skb data.
- k339: Android-format dumps (same ranges as drv3_dump_register, minus pd_sram) under load (4x) and at stalls 1-2
  before any kick, to diff word by word against an Android dump taken under load.
- 2026-12-15 Android dumps under a speed test (3, ~3 s apart, scratch android_dpdump_load1-3.txt; parsed to
  android_load_dumps.json): AO UL SRAM +0x0e0/0x0e4 = txq0/txq1 rd idx moving, +0x0ac 0xa8, +0x0ec 0xc0000, DRB rings at
  0x1_2fe60000 (stride 0x4000, 0x1000 words). For the k339 word-by-word diff.
- 2026-12-15 user saw a short internet pause on Android. dmesg (uptime 614-909 s; older lines lost to charger spam)
  + ccci_dump: DPMAIF txq w/r/rel always equal at the 10 s stats (two 2-DRB momentary pendings), tx_busy 0, no
  DPMAIF/CCIF errors; ccmni2 = the internet PDN on Android (5.2 MB rx), Wi-Fi took the default route later. No UL
  wedge on Android in that window: the pause was the network (weak signal) or the Wi-Fi switch, not DPMAIF.
- k339 RESULT: stall at TX 15131 (txq1 DRB 576, 52-byte TCP). Word-by-word diff vs Android's load dumps
  (scratch k339_diff.txt): same everywhere except addresses/sizes (our rings/BAT sizes smaller) and:
  * ul_sram +0xac/+0xec/+0xf8 nonzero on Android = txq3's byte counter / CH3_STA / WIDX23 (Android sent 3 packets on
    txq3): not config.
  * UL L2 status: Android 0x160 (empty q0/q1/q3), ours 0x460 (+ MD_NOTRDY q0).
  * pd_ul+0x14 UL_CHNL_ARB1: under load 0x3f00 (= Android) but 0x3f03 in the stall dump, taken BEFORE any kick.
    Back in k329-k335 logs: ARB1 low bits (txq0/txq1) appear exactly at every stall and stay (0x3f03); single bits came
    and went a few times before (k329 0x3f01, k330 0x3f02 twice). Nobody on the AP writes them (Android code never
    touches ARB1; ours only ORs 0x3f00). At boot ARB1 = 0x1 (the modem's/HW's). Best lead so far.
- k340: ARB1 changes said each poll (<= 60, with UL state); at a stall (after the dump, before kicks) ARB1 written
  without its low bits, then (if they stay) written back as read (W1C?), read index checked 1 ms and 6 ms later.
- k340 RESULT: ARB1 low bits are READ-ONLY per-txq "pending, not served" status: set whenever a txq has DRBs waiting
  with ARB0 off, cleared once served (60 changes in the first ~35 s of data); writes do not change them. At a stall
  they stay set only because the queue stays pending: a symptom, lead closed. New: the stall's exact state (STA2
  0x2111xxf3 / STA3 0x8400a2) also appears transiently right after our ARB0 re-arm and clears in 2-11 ms when ARB0
  drops back to 0; at a stall it never clears. Stall at TX 4053 (txq1 DRB 1948, 52-byte TCP).
- Next candidate (not yet compared): the modem's start-up configuration from the AP (ap_query_md_feature reply
  feature_set, runtime data) vs Android's, since the engine waits on the modem side and only ours never resolves.
- Startup comparison: the HS1 runtime-data reply (addresses, sizes, MPU ranges, feature_set[1]) is word for word
  Android's. The difference found: the modem's file requests on drives T: (Android /vendor/etc/mdota) and S:
  (/mnt/vendor/nvcfg/mdota) were all answered "drive not found" (-4): MTK_OTA.mcfota, MTK_OPOTA_GENERAL/SBPID_N,
  MTK_NWOTA_SBPID_N (mtk_default + custom), misc_data/plmn/TS25/<sbp>/<mnc>.txt (asked 68 times). So the modem ran
  without its MCF OTA configuration (MTK + Xiaomi custom).
- k341: those 9 files (121 KB, copied read only from Android) served on T: from lapis_mdota.h (made by
  tools/lapis_usip/mk_mdota_header.py, build tree only, vendor data never in git); other T:/S: paths "file not
  found" (-9) like a real drive, directories answer DIR, finds on them NO_MORE_FILES. lapismodem_mdota=0: as
  before. ARB1 clear at a stall off by default (k340: no effect). Restarts still off.
- k341 RESULT: the modem took its MCF OTA files (MTK_OTA, OPOTA_GENERAL/SBPID_N, NWOTA_SBPID_N, mtk_default +
  custom; 02.txt asked 2 times instead of 68; log "nv_extrn_rst() reset success do mcf ota"). Data up to 997 KB/s,
  but the stall came anyway (TX 15554, txq1 DRB 1060, then txq0): MCF config not it (kept on). Modem alive after the
  stall (AT answered, NVRAM writes). Android's drv3_ul_idle_check: STA2 bit 11 = UL idle; ours at the stall
  0x210023f0 has it 0 (idle reads 0x1001bf0): the UL engine is stuck mid-transfer, not idle.
- Android DVFSRC (helio-dvfsrc/dvfsrc_dump, read only): CONTROL 0x652e02ab, DRAM OPP 2 of 7 (4212 Mbps), SW_BW 47/98,
  MD_HRT_BW 3, SPM PC 0x2df6, SPM DVFS CMD0-15 set; history shows DRAM levels changing. k331 saw DVFSRC +0 = 8, rest
  of 1 KB zero under iOS: DVFSRC/SPM DRAM DVFS likely never set up under iOS (the modem's bandwidth requests unserved?).
- k342: read-only dumps of every non-zero word of DVFSRC 0x1c00f000 and SPM 0x1c001000 (4 KB each) at the first
  10 s line, load1 and stall1 (lapisdp_dvfsfull=0 off). k341 kept.
- k342 RESULT (user: "data almost did not work"): the session came up as usual (same LHIF ccmni1 mapping, DHCP
  answered), but the modem never wrote one DL entry (PIT wr 0 the whole run, RX 0 from the first 10 s line, BEFORE
  the first dump), signal 1-2 bars (-111..-117 dBm). UL "stalls" here had the idle signature (STA2 0x1001bf0, rd
  index moving): a different failure (no downlink at all), not the load stall. Cause not found (network side or
  modem DL); not our read-only dumps (they came after).
- k342 DVFSRC/SPM dumps under iOS (identical at "first" and "stall1"): DVFSRC +0 = 8 (Android's CONTROL 0x652e02ab,
  bit 0 set; mainline dvfsrc has BASIC_CONTROL at +0): DVFSRC NOT enabled under iOS; its level history (+0x3b8..
  +0x4ac, 8 records 0x3c02) frozen from boot. SPM firmware IS loaded and idle (PC +0x194 0x2df6 = Android's
  SPM_PC_STA; DVFS CMD table at +0x310 0x144f005c.. vs Android 0x144f0059..). So under iOS DRAM stays at one boot
  level (no DVFS hops), and nothing answers DRAM bandwidth requests (the modem's MD_HRT/MD_SCEN included).
- k342 run 2: stall 1 at TX 693, only up to 40 KB/s (same signature: STA2 0x210023f0, 52-byte TCP, txq1 then txq0):
  the stall does NOT need high load. DVFSRC identical at "first" and "stall1" (frozen; history records differ per
  boot = boot-time records). SPM +0x21c 0xf8 -> 0x08 (Android SPM_DVFS_LEVEL 0x08) and +0x870 0xf8f8f8 -> 0x080808.
- How Android starts DVFSRC: mtk-dvfsrc-start.ko (pulled read only, disassembled) = one SMC 0xc2000506
  (MTK_SIP_VCOREFS_CONTROL) x1 = 1, "Vcore DVFS Enable"; upstream mtk-dvfsrc.c probe does the same SMC with 0 (INIT).
- k343: both SMCs (INIT, then START) once before the modem is powered, DVFSRC/SPM dumps before/after; lapisdvfsrc=0
  off. Risk: DRAM/vcore levels start to change under iOS (nobody votes display/GPU bandwidth); a hang -> hard
  reboot to Android (default slot).
- k343 RESULT: ATF VCOREFS INIT -> 0, START -> 0; DVFSRC +0 became 0x652e02ab (= Android's CONTROL), more registers
  filled (level tables at +0xfc..). The screen flickered grey every so often (user): DRAM levels now move and
  nobody votes display bandwidth under iOS. Data worked (up to 273 KB/s) but the stall came anyway (TX 1875, txq1
  DRB 388, 40-byte TCP, STA2 0x210023f0): DVFSRC is NOT the cause. Source: lapisdvfsrc default 0 again.
- Ruled out so far: ring size, ACK queue, ARB0/ARB1 policies, acks, CG_EN, 4-DRB blocks, Wi-Fi, memory placement,
  ISR emulation, MD SRAM, HS1 runtime data, MCF OTA files, DRAM DVFS, load (stalls at 40 KB/s too). Send path:
  write-combining memory + dsb sy before the doorbell, DRB layout as Android's.
- k344 (user OK): at UL stall 3 (kicks did not clear it) the modem is made to assert as Android's
  md_cd_force_assert (CCIF channel 21 AP_MD_SEQ_ERROR), then Android's exception handshake (INIT -> H2D_EXCEPTION_ACK,
  INIT_DONE, CLEARQ_DONE -> 2 s -> CLEARQ_ACK, ALLQ_RESET); exception area 0x8c010000 said before, at INIT, INIT_DONE
  + 1 s, ALLQ_RESET and 15 s after. Once per boot, no restart (data/calls gone until reboot). lapisdp_assert=0 off.
  DVFSRC off (default 0 since k343). Exception strings now mask runs of 6+ digits.
- k344 RESULT: stall 1 at TX 1235; at stall 3 the forced assert went out (channel 21); the modem's exception
  handshake ran exactly as Android's (INIT at +380 ms -> ACK, INIT_DONE +390 ms, CLEARQ_DONE +1.4 s -> CLEARQ_ACK
  at +3.4 s, ALLQ_RESET +3.4 s). The record (0x8c010000 "CCCIEDBG" + AFOUND text): only the forced assert itself:
  "[EX Early Stage][core0,vpe2,tc2] Assert fail: mcu/service/hif/nccci/src/ccci_error_code.c 168 0x0 0x0 0x0",
  context IRQ518 (the CCIF interrupt), Offender/Helper empty. No task or UL-path state in the first 64 bytes of
  each page; page +0x6000 holds a trace ring (time, id, value, address) not decoded. The DPMAIF UL stayed stuck
  through the modem's exception (STA2 0x213323f3, ARB0 0x303). The full MD exception dump (tasks, SWLA) is what
  Android's mdlogger saves from DHL/CCB memory: not read here.
- k345: k344 plus every non-zero 32-byte line of the 64 KB exception area ("LAPIS EXFULL") before the forced assert,
  1 s after INIT_DONE and 15 s after the assert (trace ring at +0x6000 and the rest).
- k345 RESULT: stall 1 at TX 402; forced assert + handshake as k344. Full 64 KB record (scratch only): the modem
  writes 0x800-0x3560 at the exception (AFOUND text, per-thread records of 0xcc bytes from 0x14f0). Symbolized
  (P53 ELF, matches): every thread is in the assert path itself (_ccci_error_code_assert, pccif0_irq1_lisr_handler,
  isrC_Main, exception_enter_setup): the record holds no state of the UL path. Dead end for the stall.
- Modem symbols: the phone's modem_a (md1img) has md1_dbginfo (LZMA, "CATICTNR", P55 = the running modem; read
  only into scratch): function name + start + end, no variables. The OS3 package's database/ has the P53 ELF with
  DWARF (nanoMIPS, machine 0xf9). Modem-side UL names worth reading: lhif_drv_check_ul_buffer_stuck_mode,
  lhif_drv_check_prb_shortage, lhif_drv_check_vrb_shortage_no_notify, lhif_drv_reg_ack_prb_stall_cb,
  lhif_drv_force_not_ready, lhif_drv_pwr_sw_ul_unlock, lhif_drv_en_dpmaif_ulq0_que, dpmaif_drv_ul_reg_sts (bss).
  No nanoMIPS disassembler installed (llvm here has none).
- ROOT-CAUSE CANDIDATE (modem code, Capstone 6 nanoMIPS on the P53 ELF; P55 symbols from the phone's md1_dbginfo):
  the modem reads UL_CHNL_ARB0 (MD 0xc001401c = AP 0x1001401c) ONCE in lhifcore_task_init into its own copy
  (0x25e82190), then writes that copy back over the register in lhif_drv_ul_enable (UL wake-up) and
  lhif_drv_en_dpmaif_ulq0_que (|9 / &~9 = its flow control of rdy q0/q3). Android (ccci_fsm.c: BOOT_WAITING_FOR_HS1
  -> ccci_hif_start(DPMAIF) -> txq0-3 rdy|arb = 0xf0f, THEN ccci_md_start) has 0xf0f in that copy. Ours set DPMAIF
  up after the PDN (k279): the copy was 0, so every modem write wiped our arbitration bits (k340: ARB0 back to 0
  2-11 ms after each re-arm); a transfer caught by that wipe never finishes.
- k346: DPMAIF clocks on and ARB0 |= 0xf0f right before the MD boot call (lapisdp_arbpre=0: off); forced assert off
  by default (lapisdp_assert=1). Watch: "ARB0 re-armed" on the 10 s line should stay near 0, and no stall.
- k346 RESULT: NOT the fix. The pre-boot write happened (ARB0 0 -> 0xf0f before the MD boot call), but ARB0 still
  falls to 0 (10 s lines; re-armed 1112 times in ~90 s, the same as before), always together with ARB1 -> 0x1 then
  0x3f00 and STA2 0x1a00. So the modem's copy is not what we wrote: something (likely a modem-side DPMAIF reset
  during its boot, before lhifcore_task_init reads it) clears AO UL first. The stall (TX 2460, txq1 DRB 584, IP v4
  len 52 TCP; then txq0) came WITH ARB0 0xf0f and stayed: the wipes are not what keeps the engine stuck.
  Next: log ARB0 at each step of the modem boot (boot status, HS1, HS2, PDN) to see when it is cleared.
- k347 RESULT: ARB0 stays 0xf0f from before the MD boot call through boot, HS1, the HS loop and the PDN (AO UL
  +0..+c all 0): the modem never clears it before we start, so its copy is 0xf0f now. After dp_start ARB0 goes 0 only
  at the modem's UL sleep. Stall still came (TX 22610 after ~3 MB/s peaks; txq1 DRB 1128, IP v4 len 68 TCP).
- lhif_drv_ul_enable read in full: enable(0) = ARB0 := 0, then if any txq pending count (MD 0xc022dde0..0xc022ddf0,
  low 16 bits) is non-zero ARB0 := copy and fail; else UL path off (0xb1206000 bit 4, desc TLB off). enable(1) = UL
  path on, ARB0 := copy. Our per-send/idle re-arm (lapisdp_kick bit 1, since k292) forces the engine on while the
  modem's UL side is asleep: likely the stall. k348: kick mask 0x26 (no ARB0 re-arm) + k346 pre-boot 0xf0f.
- k348 RESULT: NO STALL. 92 10-s lines (~15 min), RX 234960 / TX 69694 packets, peaks ~2.3 MB/s, 0 UL stalls, 0
  kicks, 0 drops, ARB0 re-armed 0 (ARB0 0 between bursts = the modem's UL sleep, as Android). ROOT CAUSE: our ARB0
  re-arm (since k292) forced the UL engine on while the modem's UL side was asleep; it was needed only because we set
  DPMAIF up after the modem had saved ARB0 = 0. Fix = ARB0 0xf0f before the MD boot (k346) + no ARB0 writes after
  (k348, lapisdp_kick 0x26). Debug left on: k342 DVFS dumps, k347 arb_watch (boot only), k344 assert (off).

### Settings -> Cellular (2026-12-15)
- User: Settings has no Cellular row (only an Ethernet-like entry). Settings (Preferences.app, Swift, outside the
  shared cache) decides it from CoreTelephonyClient: getSubscriptionInfo:, getSIMStatus:completion:,
  copyRegistrationDisplayStatus:completion:, getActiveContextsWithCallback:, plus _CTServerConnectionGetCellularData
  Settings / GetRadioModuleIsDead / IsUserIdentityModuleRequired (imports: interposable). No CommCenter here, so all
  fail. The page itself is SettingsCellular.bundle (more CT calls).
- k349 (k348 kernel, root only; backups ~/ios27/root26-darwin.apfs.pre-k349, inject.conf.pre-k349): cttrace also in
  Preferences: its CoreTelephonyClient method list with types + every call. Sent as gz (remote).
- k349 RESULT: nothing from Settings: cttrace's constructor returns unless the process is callservicesd. Also seen:
  Settings' main thread hung >3 s inside AppleEthernetSettingsPreferences (the Ethernet page).
- k350 (root only; backups root26-darwin.apfs.pre-k350, libhakios-cttrace.dylib.pre-k350): cttrace runs in
  Preferences too, more classes (CTXPCServiceSubscriptionInfo, CTRegistrationDisplayStatus, CTXPCServiceActiveContexts,
  CTDataSettings...) and protocols (CoreTelephonyClient*Delegate, CTXPCService*Interface).
- k350 RESULT: Settings asks -[CoreTelephonyClient getSubscriptionInfoWithError:] -> nil and getMobileEquipmentInfo:
  -> nil, nothing else at the main page. Context class: initWithUUID:andSlot: (q), setIsSimPresent/Good/Hidden/
  DataOnly: (B), setLabel:/setLabelID:/setUserDataPreferred:/setUserDefaultVoice: (@); info: setSubscriptions:,
  setSubscriptionsInUse:, setSubscriptionsValid: (@). cttrace's objc_copyClassList at start hung Settings >3 s once.
- k351 (root only; backups root26-darwin.apfs.pre-k351, inject.conf.pre-k351): device/xnu27-userland/ctsettings.c
  (libhakios-ctsettings.dylib in Preferences): getSubscriptionInfoWithError: / getSubscriptionInfo: (callback) answer
  one subscription (fixed UUID, slot 1, SIM present+good, data+voice preferred) when CoreTelephony gives nil.
- k351 RESULT: no row. The made-up subscription reached Settings (slot, SIM good, data+voice read), then Settings asked
  getSIMStatus:error: (nil) and -[CoreTelephonyClient supportsCellular] -> 0. Settings still hangs in the Ethernet
  page (AppleEthernetSettingsPreferences, up to 13 s).
- k352 (root only; backup root26-darwin.apfs.pre-k352): ctsettings also answers supportsCellular YES and
  getSIMStatus:error: "kCTSIMSupportSIMStatusReady".
- k352 RESULT: no row; all three answers given (subscription, SIM ready, supportsCellular YES). Settings' binary
  imports MobileGestalt_get_cellularDataCapability / _get_telephonyCapability (+ wifi, hotspot, ... 21 in all).
- k353 (root only; backup root26-darwin.apfs.pre-k353): ctsettings interposes those two -> true.
- k353 RESULT: SETTINGS -> CELLULAR SHOWS (user photo): Cellular page (Cellular Data switch off, usage Zero KB, call
  time) and Personal Hotspot. The two MobileGestalt answers were the gate. No data-enabled getter on
  CoreTelephonyClient: the switch goes through its XPC proxy (synchronousProxyWithErrorHandler:, 18 calls).
- k354 (root only; backup root26-darwin.apfs.pre-k354): ctsettings wraps those proxies in an NSProxy forwarder that
  logs each message's selector + argument types once ("ctsettings: ... proxy"), then passes it on.
- k354 RESULT: the proxy carried no data-enabled message (usage, carrier bundle, capabilities, SIM toolkit...). The
  switch is ObjC in Settings' cellular controller: -cellularDataEnabled: / -setCellularDataEnabled:specifier:, which
  use CoreTelephony's C functions (_CTServerConnectionGet/SetCellularDataIsEnabled; no CommCenter).
- k355 (kernel + root; backups lms_pre_k355.c, lapis_cell_pre_k355.c in scratch, root26-darwin.apfs.pre-k355,
  inject.conf.pre-k355): kernel hw.cell.data (lapis_cell.c; off = en1 link down, TX/RX dropped, modem session kept;
  on at every boot). ctsettings finds the class with those two methods as images load and answers/sets hw.cell.data.
  cttrace out of Settings again (its start scan hung Settings).
- k355 RESULT: switch still off: no class with -cellularDataEnabled:+-setCellularDataEnabled:specifier: (wrong names).
  SettingsCellularUI has PSUICoreTelephonyDataCache -isCellularDataEnabled / -setCellularDataEnabled: and
  PSUICellularDataSpecifier -isCellularDataEnabled: / -setCellularDataEnabled:specifier:.
- k356 (root only; backup root26-darwin.apfs.pre-k356; k355 kernel): those four hooked when SettingsCellularUI loads
  (types checked, else logged and left).
- k356 RESULT: all four "no -[...]": the image-added callback runs before the runtime has SettingsCellularUI's
  classes. Control Center's cellular button is not in ConnectivityModule.bundle (only airplane/hotspot/buttons there):
  a separate job.
- k357 (root only; backup root26-darwin.apfs.pre-k357; k355 kernel): the hooks from the main queue, retried every
  100 ms until the classes exist.
- k357 RESULT: CELLULAR DATA SWITCH WORKS (user: off cuts data, on brings it back; log: all four hooked 100 ms after
  SettingsCellularUI, en1 link down/up, DHCP again). After the toggle the page's rows went grey, and Settings showed an
  "en0"-style Ethernet entry again (en1 is an Ethernet-type ifnet: Settings' Ethernet section lists it when its link
  comes up; not fixed yet).
- k358 (root only; backup root26-darwin.apfs.pre-k358; k355 kernel): -[PSUICellularController
  shouldCellularDataSpecifiersBeEnabled] -> hw.cell.data.
- k359 (root only; backup root26-darwin.apfs.pre-k359; k355 kernel): ctsettings: -[PSSystemConfigurationDynamicStore
  EthernetWatcher hasEthernetNetworkInterfaces] NO (the en0/Ethernet entry); CoreTelephonyClient getSupportedDataRates
  (sync + completion: CTSupportedMaxDataRates initWithRates: 0..3), getMaxDataRate (3), setMaxDataRate (remembered,
  modem NOT told), getSupports5G YES; block signatures and the rates' description logged. Personal Hotspot: real
  tethering needs Wi-Fi AP mode in our Wi-Fi driver + NAT to en1: not attempted.
- k358 RESULT: off worked, then the switch itself was greyed (k358's shouldCellularDataSpecifiersBeEnabled = data on).
- k360 (root only; backup root26-darwin.apfs.pre-k360; k355 kernel): k359 + that answer always YES.

### VoLTE / Wi-Fi Calling (2026-12-16)
- k360 RESULT: the Cellular Data switch no longer greys out (works off/on). Voice & Data still not shown (later).
- Android (user's getprop/ps): no volte_ua/volte_stack/volte_imcb; only com.mediatek.ims; ro.vendor.md_auto_setup_ims=1,
  vendor.ims.eims.pdn.info=ims_0_101, volte/wfc enable=1: the IMS stack is IN THE MODEM, Android only configures it.
- The P53 modem has the IMS AT set: +EIMSCFG, +EIMSPDN, +EIREG, +EVADSREP, +ECFGSET/GET, +EWFC/+EWFCP, +EIWLPL,
  +EPDNHANDOVER, +EIMSXUI, +CAVIMS ... Under iOS we send none of them and the modem reports no IMS URC.
- Next: tools/lapis_ims_capture.sh (read-only, masked radio logcat around an airplane + Wi-Fi Calling toggle) to get
  RIL's exact sequence; then send it from the kernel (needs OK: modem state).
- ims_cap (Android boot + airplane toggle, read-only): VoLTE registers ~11 s after the IMS config. Order at boot:
  AT+EIAREG=1 -> IMS_SET_CONFIG (MIPC 0x0a00; logged as AT+EIMSCFG=1,1,1,1,1,1 = volte,vilte,wfc,viwifi,sms,eims;
  first a "disable" 1,1,1,1,1,0) + AT+EXCAPUAS="<UA>" -> IMS bearer init -> APN_ADD_PROFILE_LIST (MIPC 0x0113, the
  APN list incl. the "ims" APN, IPv6) -> the MODEM itself activates the ims PDN (aid 1, interface 101) -> +EIREG=1,...
  +CIREGU:1. Android's SETUP_DATA_CALL(ims) comes after registration (it only binds). Airplane off: EIMSCFG again,
  registered 8 s later. Without Wi-Fi: EIMSCFG=1,1,0,0,1,1. The modem's AT parser has +EIMSCFG
  "(0,1,3),(0,1,3),(0,1),(0,1),(0,1),(0,1)" and +EAPNSET (k269-k271 notes: its index semantics were unclear).
- The capture mask missed unquoted APN/operator in DataProfile lines (scratch copy only; never quote it). Mask fixed.
- Plan k361 (needs OK, modem state): after registration AT+CIREG=2, AT+EIMSCFG=1,1,0,0,1,1 (VoLTE only), log
  +EIREG/+CIREGU/+CGEV for the ims PDN. If no ims PDN: give the modem the ims APN (EAPNSET).
- k361 (kernel; root = k360's; lapisims=0 turns it off): once registered and the data steps are done: AT+CIREG=2,
  AT+EIAREG=1, AT+EIMSCFG=1,1,0,0,1,1, AT+EIMSCFG?, AT+CIREG? at +15 s and +45 s. "LAPIS IMS:" lines say +CIREGU
  changes and any second "+CGEV: ME PDN ACT" (data_aid now keeps the first). Backup $S/lms_pre_k361.c.
- k362 (in the source, next build): hw.cell.net type 0 while hw.cell.data is off: the status bar drops LTE/5G (bars and
  operator stay), as an iPhone does. Backup $S/lms_pre_k362.c. Compiles; not on the phone yet.
- k361 RESULT: CIREG=2 / EIAREG=1 / EIMSCFG=1,1,0,0,1,1 all OK, EIMSCFG? only OK, +CIREG: 2,0,0 at +15 s and +45 s,
  no second PDN: the modem does not open the ims PDN by itself here (Android gives it the APN list first).
- k362 (kernel; backups $S/lms_pre_k362.c, lms_pre_k362b.c): after EIMSCFG, MIPC DATA_ACT_CALL_REQ for "ims"
  (0x0102 2, 0x010a 3, IPV4V6, data_cap4 layout); its CNF kept apart (ims_act_tx: no en1/DPMAIF changes);
  "LAPIS IMS: k362: the ims PDN: UP/refused"; CIREG? at +15/+30/+60 s. Plus the k362 status-bar change above.
- k362 RESULT (adb pull, user present): status bar LTE/5G follows the data switch (WORKS). The ims PDN came up (MIPC
  CNF 0, IPv6 link-local, +EIF: 202 ifchange) but no IMS registration (+CIREG: 2,0,0); +EIF: 202 ifdown with the
  call (CS fallback). No MIPC IMS indications reach us at all (Android gets IMS_STATE/PDN/REG/VOPS_IND).
- Android boot radio log (adb, read-only, scratch only): IMS_SET_CONFIG type 1 "mtk_ct_volte_support"="2", type 0
  010101010100 then 010101010101 (= EIMSCFG); APN_ADD_PROFILE_LIST 05.391 -> modem's own ims PDN 05.812 -> EIREG=1
  06.45. The list's TLV is secret (masked in the log). libmtk-ril.so (pulled from /vendor, scratch only, not
  committed): the AT RIL syncs the table with AT+EAPNLOCK=1, AT+EAPNSET="<apn>",1,"<user>","<pwd>",
  AT+EAPNSET="<apn>",2,"type=...;protocol=...;roaming_protocol=...;authtype=..;carrier_enabled=1;max_conns=0;
  max_conns_time=0;wait_time=0;bearer_bitmask=%u;inactive_timer=0", AT+EAPNLOCK=0; ims entry string is literal
  in the lib. libmtkmipc-ril.so: RmmDcEventHandler::fillMipcApnItem(mipc_apn_profile_v2_struct4&).
- The scratchpad was cleared by the system (capvenv, mdtools, older lms_pre_* backups gone).
- k363 (kernel, img 7ceb1d75; backup $S/lms_pre_k363.c): CIREG=2, EIAREG=1, EIREG=1, EIMSCFG=1,1,0,0,1,1, EAPNLOCK=1,
  EAPNSET ims 1 and 2, EAPNLOCK=0, then CIREG? x3; no forced PDN (lapisims=2 adds k362's MIPC call).
- k363 RESULT: EAPNLOCK=1, EAPNSET ims 1/2, EAPNLOCK=0 all OK; AT+EIREG=1 CME 100; +CIREG: 2,0,0 x3; no ims PDN; calls
  CS (data stops in calls).
- k364 (kernel; backup $S/lms_pre_k364.c): the same config + ims APN at tt 34.5-37.6 s, BEFORE AT+EFUN=1 (40 s);
  after registration only CIREG? x3. Idea: the modem sets the ims PDN up at attach (Android airplane: registered 8 s
  after radio on with no new APN list).
- k364 RESULT: all config + ims APN OK before EFUN=1, attached AcT 13 (NSA), +CIREG: 2,0,0, no ims PDN, CS calls.
- Android MIPC (boot radio log): INTERNAL_REGISTER_CMD_REQ 0x030b (sim 0xff, TLV 0x0100 u16) for 0x8b04 0x8b06 0x8601
  0x8603 0x8901 0x8303 0x8305 0x8903 0x8905 0x8307 0x8b02; APN_SET_PROFILE_STATUS_REQ 0x010b TLV 0x0101 u8 1; at ims
  PDN up the modem sends INTERNAL_EIPSPI_CMD 0x8305 x2 (index 0/1, SPI range 0x100-0x0fffffff, ESP) and the RIL
  answers INTERNAL_EIPSPI_RSP 0x8306 (index, u8 0, 0x8102 u32 SPI); IMS registered 0.6 s later.
- k365 (kernel; backup $S/lms_pre_k365.c): register 0x8305 + profile status 1 at tt 34.1/34.3 s, EIPSPI answered
  (pseudo-random SPI in range); mipc_send can now send a RSP (sim/txid of the CMD, no CNF wait).
- k365 RESULT: REGISTER_CMD 0x8305 and APN_SET_PROFILE_STATUS both result 0; no ims PDN, no EIPSPI_CMD, CIREG 2,0,0.
  We receive NO MIPC indications at all (only CNFs).
- Android's first MIPC: INTERNAL_TEST_REQ 0x0305 (sim 0xff), INTERNAL_OPEN_REQ 0x0301 (sim 0xff: 0x0100 u32 2,
  0x0101 "/dev/ttyCMIPC1\0", 0x0102 u8 1; CNF 0x0302: result 0, 0x0100 0, 0x0101 u32). mnld does the same with "gnss".
- k366 (kernel; backup $S/lms_pre_k366.c): TEST + OPEN ("/dev/ttyCMIPC0", our MIPC0 port) at tt 33.5/33.8 s before
  the IMS steps; indications said once per id (0x4axx/0x4bxx always).
- k366 RESULT: TEST CNF (no result TLV), OPEN CNF result 0 (0x0100 0, 0x0101 u32); still no indication at all, no
  IMS. DATA BROKE: after OPEN the ACT_CALL CNF has the address TLVs with bit 15 set (0x8104/0x810e/0x810f/0x8121):
  our exact-type matches missed them, en1 never came up.
- k367 (kernel; backup $S/lms_pre_k367.c): bit 15 dropped for matching (secret TLVs not printed).
- APN_ADD_PROFILE_LIST layout RE'd (libmtkmipc-ril.so fillMipcApnItem + requestSyncApnTable, libmipc.so
  mipc_msg_add_array/add_idx; matches the boot log message: plen 1176 = 8 + 16 + 4 x 288): TLV 0x0100 u8 count; raw
  16-byte array header {u16 0x8101, u16 0, u32 0, u32 0, u16 first type (0x10000-count), u16 count}; then one TLV per
  profile, 284-byte mipc_apn_profile_v2_struct4 (offsets in the k368 comment). getMipcApnType: Android IMS bit 6 ->
  MIPC 2, default bit 0 -> 1; getProtocolType IP 1, IPV6 2, IPV4V6 3.
- k368 (kernel; backup $S/lms_pre_k368.c): after attach (ims queue step 8) APN_ADD_PROFILE_LIST with the cid 0
  internet APN (profile 0, default, IPV4V6) and "ims" (profile 2, ims, IPV6 / roaming IP), then CIREG? x3.
- k368 RESULT: data OK before/after calls (k367 fix works); APN_ADD_PROFILE_LIST CNF result 0 echoing both items (the
  modem filled +0x04 with its numeric PLMN), still +CIREG: 2,0,0, no ims PDN, no indications.
- k369 (kernel; backup $S/lms_pre_k369.c): AT+ECFGGET volte_support / wfc_support / mtk_ct_volte_support (read-only)
  at 32.4-33 s; IMS_SET_CONFIG type 1 mtk_ct_volte_support="2" at 34.4 s; OPEN port name "/dev/ttyCMIPC1".
- k369 RESULT: BROKE everything: from the first AT+ECFGGET="volte_support" no AT answer at all (EFUN=1 unanswered,
  no radio); IMS_SET_CONFIG type 1 mtk_ct_volte_support result -1. Do not send AT+ECFGGET (or: it and the
  ttyCMIPC1 port name changed together; one of them hung the AT channel).
- k370 (kernel, img sha in SHA256SUMS): k368's code again (lms_pre_k369.c restored; the k369 file kept as
  $S/lms_k369_bad.c).
- Android boot log: IMS features go over MIPC, IMS_SET_CONFIG 0x0a00 {0x0100 u32 0, 0x0102 01 01 01 01 01 01}
  (first 1,1,1,1,1,0 then all 1s), plus IMS_GET_STATE 0x0a04 {0x0100 u8 0}; AT+EIMSRCS=0,0 is AT.
- k371 (kernel; backup $S/lms_pre_k371.c): k370 + that IMS_SET_CONFIG type 0 all-1s at 34.4 s (before radio on).
  One change only.
- k371 RESULT: no VoLTE; "result -1" for IMS_SET_CONFIG was OUR parser (skipped CNF ids with odd low byte, 0x0a01):
  the modem said 0. So k369's mtk_ct_volte_support may also have been accepted.
- Why no indications ever: libmipc mipc_msg_register_ind_api -> INTERNAL_REGISTER_IND_REQ 0x0307 {0x0100 u16 id}
  per indication (not in Android's log; its 0x0309 unregisters are). Android gets IMS 0x4a01/03/05/06/07 and WFC
  0x4b02/05/07; 0x4a03 IMS_PDN_IND came 3 ms after its first IMS_SET_CONFIG.
- k372 (kernel; backup $S/lms_pre_k372.c): registers 0x4a01 0x4a03 0x4a05 0x4a06 0x4a07 (sim 0xff) at 33.84-34.04 s;
  CNF result parsed for any id < 0x4000.
- k372 RESULT: INDICATIONS ARRIVE (sim byte 17): IMS_VOPS_IND 0x0100=1 (VoPS), IMS_STATE_IND 0, IMS_REG_IND not
  registered (0x0105=10, 0x0107 report type 1/3/4), no IMS_PDN_IND; +CIREG: 2,0,0.
- Android order: 0x0113 APN list -> 0x0101 APN_SET_IA -> ... -> 0x020d DATA_ALLOW -> IMS_PDN_IND 60 ms later.
- k373 (kernel; backup $S/lms_pre_k373.c): "@apnlist" data step between @config and @allow (APN list right before
  DATA_SET_DATA_ALLOW); the ims queue no longer sends it.
- k373 RESULT: DATA BROKE: with the list before the allow, DATA_ACT_CALL refused (result 0x1416f1) both tries; no
  IMS_PDN_IND. Fallback = k372.
- k374 (kernel; backup $S/lms_pre_k374.c): list items get bearer bitmask +0xf4 = 0x7ffdffff (was 0).
- k374 RESULT: **VoLTE REGISTERED** (+CIREG: 2,1,5): IMS_PDN_IND, IMS_STATE, SIP_REG_INFO and IMS_REG came right after
  the internet data call; calls now IMS (+CLCC mode 20, was 0) with audio. Keys: indications registered (0x0307),
  APN list (with bearers 0x7ffdffff) before DATA_SET_DATA_ALLOW. Data still stopped in calls: our own k295 hold in
  lapis_dp_transmit ("data sends held until it ends").
- k375 (kernel; backup $S/lms_pre_k375.c): no hold while ims_reg == 1 (circuit calls still hold).
- k375 RESULT: **DATA WORKS IN VoLTE CALLS**, calls fine; the far side hears a slight echo of itself (VoLTE only;
  CS calls were clean since k313; same AFE path / earpiece params / 48 kHz SPH rate).
- k376: k375 kernel, cmdline + lapiscall_ul_db=18 (was 24 since k304) to see if the echo drops.
- k376 RESULT: lapiscall_ul_db=18 -> NO ECHO, voice good (keep 18 for VoLTE). Data fine in call 1 and after (to
  2 MB/s); in call 2 the modem dropped the internet PDN (+EIF: 101, ifdown; call ended 2 s later), then ims PDN
  cycled (202 down, 301 up/down, 402 up); internet never re-made -> no data till reboot. Device felt warm (crash
  loops of some daemons exist since before VoLTE: k368 had 47 "Terminating app"; safetyalertsd among them).
- k377: DID NOT BUILD (strstr; files removed from the phone). k378 = the same with strnstr (kernel; backup $S/lms_pre_k377.c; cmdline keeps lapiscall_ul_db=18): +EIF <inet id> ifdown -> k314's
  "on again" (data steps from DATA_SET_CONFIG), allowed during a VoLTE call; max 30 per boot.

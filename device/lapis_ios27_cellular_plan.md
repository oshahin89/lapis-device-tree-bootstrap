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

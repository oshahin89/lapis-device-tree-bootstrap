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

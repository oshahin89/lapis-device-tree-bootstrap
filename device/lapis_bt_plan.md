# Lapis iOS 27: Bluetooth plan (started 2026-12-07)

## What is already there

- **Darwin side (hakios, reusable as is):** `reference/hakios-xnu-kernel/include/board/bt.h` + `drivers/board/bt_host.c` +
  `drivers/iokit/BoardBluetooth.cpp`. A controller driver only gives `struct board_bt_controller { send(one H4 packet), receive(one
  H4 packet, wait_ms) }` and calls `board_bt_start()` / `board_bt_publish()`. bt_host.c makes the IORegistry service `bluetooth`,
  `/dev/btwake|btreset|btpoweroff`, the kernel control `com.apple.uart.sk.bluetooth` and the Skywalk pipe, and patches the answers
  Apple's stack wants changed on a MediaTek controller (`bt_hci.h`, `bt_quirks=`).
- **Order of work for a MediaTek phone:** `reference/hakios-mt6768/docs/bluetooth-mtk-porting.md` (MT6768 + MT6631, proven on the
  Infinix X6826B): chip up -> BT function on -> one packet each way -> the six first HCI commands -> bluetoothd (jobs, BlueTool answered
  in-process, keybag) -> the address (`local-mac-address`, Wi-Fi's + 1).
- **The chip up:** Wi-Fi already brings conninfra and the MT6631 A-die up under XNU (lapis_wifi.c, k64+), so step 1 is mostly done.

## What is different on the MT6878

Android: `bt_drv_6878.ko` = MiCode MTK_kernel_modules `connectivity/bt/mt66xx/btif` built with BT_PLATFORM 6878 (sparse clone in
`reference/micode-mtk-modules`, branch lapis-v-oss). For 6878 its Kbuild sets:

- `SUPPORT_BEIF=1`: the HCI transport is **BEIF**, a shared-memory pair of rings in EMI (`btif/btmtk_beif.c`: header key
  0x55665566, host->chip and chip->host buffers with tx_push / rx_pop indexes, 0xDEADBEEF guards) with an interrupt each way
  (CCIF / BGF2AP SW IRQ) -- not the BTIF UART the X6826B used. Simpler to drive than BTIF/STP: no framing, whole H4 packets.
- `SUPPORT_BIN2IMG=1`: the BT/MCU firmware (`/vendor/firmware/soc7_0_ram_{mcu,bt}_1{,a,b}_1_hdr.bin`) is placed in EMI by conninfra's
  side, and the BT driver only checks it (`bgfsys_check_conninfra_ready`) and reads the version.
- `CFG_BT_ATF_SUPPORT=0`: `bgfsys_power_on()` is plain register writes (`include/btif/platform_6878.h` ~line 1216): BGF CPU reset,
  BGFSYS_ON_TOP power (0x42540080), ISO/ack polls, `CONN_INFRA_CFG_BT_PWRCTLCR0` BT_FUNC_EN, then MCU idle poll.
- Then `_send_wmt_power_cmd` (WMT func on) and the calibration/antenna/connfem WMT commands of `btmtk_set_power_on()`.

## B1 result (Android, 2026-12-07; device/captures/lapis_bt_android_toggle_2026-12-07.txt, not committed)

- BT on: `bt_hw_and_mcu_on support bin to img` -> FW version `t-neptune-sp-soc7_0-2411-tc8sp-RAYAS_SOC7_0_E1_ASIC_MT6631-...`,
  bgfsys version 0x02090000, MCU pc moves (0xf000006a -> 0x00902b72), sw_dbg_ctl 0x1d1e; patch file `soc7_0_ram_bt_1_1_hdr.bin`.
- **BEIF ring at phys 0x869a0000, 32 KB (16304-byte buffers), key 0x55665566, host_ctrl_offset 32**: inside the CONNSYS EMI
  reservation 0x85e00000 + 0xd00000 that LK fills from the `connsys_bt_a` / `connsys_wifi_a` partitions -- the same LK images
  lapis_wifi.c already uses under XNU. So the BT firmware is most likely already in EMI when iOS boots; B2 only powers BGFSYS on.
- Android's sequence after BEIF: BT_FW.cfg, connfem (BT vid/pid 0: ignored), WMT antenna cmd (chip 6878, A-die 6631), TSSI cfg,
  WMT power on, UTC sync, blank status; then HCI (first vendor command `01 2D FC 01 01` -> `0E 08 01 2D FC 00 ...`).
- BT off: WMT power off, `bgfsys_power_off`, `ConnInfra power off`.

## Steps

- **B1 (Android, read-only):** capture a stock BT-on: `dmesg` `[BT_Drv]` lines while toggling BT in Android, the BEIF EMI address and
  header, the BGF/CONN registers `bgfsys_power_on` touches (via `/proc/driver/conninfra_dbg`, NEVER the 0x1807xxxx semaphore regs),
  which firmware variant (1 / 1a / 1b) loads.
- **B2 (XNU, lapis_bt.c, boot-arg lapisbt=1):** after lapis_wifi's conninfra bring-up: firmware into EMI as conninfra does, then
  `bgfsys_power_on`, MCU idle, BEIF header check. Log each step before it (a hang leaves the last line).
- **B3:** BEIF send/receive + WMT power-on, then the six HCI commands (Reset, Read_Local_Version, Read_BD_ADDR, Features, Buffer
  sizes) answered with status 0 -- in the log.
- **B4:** `board_bt_start` + `board_bt_publish` (hakios bt_host.c, as lapis_wifi plugs into sta.h), address = Wi-Fi's + 1.
- **B5 (userland):** bluetoothd + BlueTool answered in-process for iOS 27 (the X6826B's bluetoothd fix is tied to 16.5 offsets: redo
  for 27.2.1), then Settings -> Bluetooth on, scan.

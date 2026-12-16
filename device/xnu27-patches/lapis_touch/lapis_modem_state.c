/*
 * Lapis MT6878 modem: what state LK leaves it in (boot-arg lapismodem_state=1).
 *
 * Android's CCCI driver (mt6878-devs android_kernel_device_modules, eccci/fsm/md_sys1_platform.c) asks ATF through
 * MTK_SIP_KERNEL_CCCI_CONTROL (0xc2000505), MD_POWER_CONFIG (6), with the questions MD_CHECK_DONE (3, 0 = "BROM
 * PASS"), MD_CHECK_FLAG (2, four flags) and MD_BOOT_STATUS (4: boot_ret, status 0 and 1; mt6878 expects
 * 0x544300F1). LK loads the modem image itself (Android's /sys/kernel/ccci/lk_md: "LK load MD success!"). Here only
 * those three questions, 20 s and 40 s after start, each answer said. No power, clock, reset, memory or radio
 * change: no MD_KERNEL_BOOT_UP, no flight-mode or clock request, no MMIO of ours.
 *
 * k212: BROM pass, flags 1, boot status 0x544300F0 at 20 s and 40 s: one step short of 0x544300F1. Android's
 * md_cd_start ends with md_cd_let_md_go: MD_POWER_CONFIG, MD_KERNEL_BOOT_UP (0), "set MD boot slave".
 * k213 (lapismodem_state=2): at 20 s, if the status is still 0x544300F0, that one call on the modem as LK left it
 * (no power cycle, no PMIC, clock or flight-mode request of ours), then its boot status each second for 60 s,
 * said when it changes. Nothing else: no CCIF, no shared memory, no AP-side file server.
 *
 * k213: the call alone was answered (ret 0, boot_slave 1) but the status stayed 0x544300F0. Android's own log
 * (/proc/ccci_dump) shows the power cycle it does first. k214 (lapismodem_state=3) does the same, as the mt6878
 * sources do it (mtk-scpsys-mt6878.c's "md" domain with scpsys_md_power_off/on, md_sys1_platform.c):
 *  off: bus protection on (infracfg_ao 0x10001000: set 0xc54 = bit 9 / sta 0xc5c, set 0xc44 = bit 11 / sta 0xc4c;
 *       nemicfg_ao_mem 0x10270000: set 0x84 = bits 6-7 / sta 0x8c), SPM MD_PWR_CON 0x1c001e00 PWR_ON (bit 2) off,
 *       wait PWR_ACK (bit 30) 0, EXT_BUCK_ISO 0x1c001f24 bits 0-1 on (no RST_B: REMOVE_MD_RSTB), 4 ms, flight mode
 *       on (ATF MD_FLIGHT_MODE_SET 7, 1), topckgen CLK_MODE 0x10000000 bits 8-9 on (md1_clk_mod 0x300);
 *  on:  CLK_MODE bits 8-9 off, flight mode off (7, 0), ISO bits off, PWR_ON on, wait PWR_ACK 1, bus protection off
 *       (clr 0x88, 0xc48, 0xc58, each sta cleared), then MD_KERNEL_BOOT_UP. The PMIC step sets the voltages they
 *       already have (Android's log), so it is left out. Each register said before and after.
 *
 * k215 (lapismodem_state=4): k214 again, then only looks at the AP CCIF (0x10209000; the modem's doorbell to us):
 * its clock gates (infracfg_ao CG1 sta 0x10001094: CCIF_AP bit 23, CCIF_MD bit 26, CCIF1 12/13; a set bit = off)
 * are said first, and if they are off they are turned on (clr 0x1000108c), as Android's ccif_set_clk_on does,
 * since a read of a block without its clock may stall the bus. Then CON/BUSY/START/RCHNUM every 10 ms for 60 s,
 * each change said, and the 512-byte channel SRAM (0x10209100) dumped at the first RCHNUM and at the end. Nothing
 * written to CCIF: no ACK, so whatever the modem raises stays raised.
 *
 * k216 (lapismodem_state=5): k215, then the reply Android sends (md_ccif_sram_rx_work -> prepare_runtime_data ->
 * md_cd_send_runtime_data_v2, multi-MPU v2_1): Android's AP runtime data (64 ccci_runtime_feature entries, 0x370
 * bytes, from its /proc/ccci_dump; random seed and CLIB time made fresh) at MD 0x4001e800 = AP 0x8c01e800 (SMEM,
 * outside iOS's RAM), up_header (0, 0xac, CCCI_CONTROL_TX 1, MD_INIT_CHK_ID 0x5555ffff) + ap_query_md_feature_v2_1
 * at CCIF SRAM +0xf0/+0x100, ACK of channel 15, then BUSY/TCHNUM = 15 (H2D_SRAM), as md_ccif_send does. Then
 * 60 s of watching: RCHNUM/BUSY/START, the SRAM's first 0x60 bytes at each new RCHNUM, the boot status.
 * k216 result: reply taken (BUSY cleared at once), no data channel raised, D2H_EXCEPTION_INIT 15.7 s later.
 *
 * k217 (lapismodem_state=6): k216, and 5 s after D2H_EXCEPTION_INIT (and at the end) the modem's exception area
 * (EXCEPTION_SHARE_MEMORY, MD 0x40010000 = AP 0x8c010000, 64 KB: MDCCCI_DBG + MDSS_DBG with ex_overview_t, whose
 * assert record holds the file path and line) is read: the first 0x40 bytes of each 4 KB page, and its printable
 * runs of 6+ characters (at most 60; runs of 10+ digits masked so no identifier can reach the log).
 * k217 result: "[EX Early Stage] Assert fail: mcu/driver/ccismcore/src/ccismcore_ccci.c 1373 0x15f0" (modem
 * NR17.R1.MP5.TC8.PR2.SP.V5.P55). ccismcore = the modem's side of the CCIF ring buffers, which the runtime data
 * puts at MD 0x40043000 (0xb4280 = exactly Android's 16 gen98+ queues) and 0x400f7400 (exception rings), and which
 * Android formats at probe (md_ccif_normal/exp_ring_buf_init: ccci_create_ringbuf) before the modem starts. iOS never did.
 *
 * k218 (lapismodem_state=7): k217, with both ring areas formatted as Android does (zeroed; per queue 0xEE0000EE x2,
 * rx/tx read/write/length, buffers, 0xFF0000FF x2) and the CCIF SRAM zeroed, before the start call. After the reply,
 * each data queue the modem raises (RCHNUM bits 0-14) gets its rx ring said (read/write/length, first 16 bytes at
 * read: the ccci_header with its channel). Nothing is consumed or answered.
 * k218 result: rings OK; 10 ms after the reply the modem put 0x1c8 bytes in queue 1 (CCCI_RPC_RX): an
 * IPC_RPC_GET_GPIO_ADC_OP v2 request (24 + 4 + 425 bytes). Unread, it asserted at ccismcore_ccci.c 2062.
 *
 * k219 (lapismodem_state=8): k218, then for 60 s every data queue the modem raises is read as Android does
 * (ACK; packets 0xAABBAABB len | ccci_header data | 0xCCDDEEFF x2, 8-byte aligned; read pointer moved) and said.
 * CCCI_RPC_RX requests are answered on queue 1 as port_rpc.c does: GET_GPIO_ADC (v1 271 / v2 425 bytes: ret 0, output 0x0F-filled =
 * "pin not found", as Android gives for a name missing from its DT), GET_EINT_ATTR (Android's DT: SIM1 interrupts 0,
 * debounce 10 ms, polarity/sensitivity 0 (level low), socket 0, dedicated 0, src-pin 1; SIM2's node is empty:
 * error), anything else FS_NO_OP (-1). Reply header: channel CCCI_RPC_TX, per-channel seq from 0, assert bit 1
 * (boot phase), op | 0xFFFF0000. Other channels are only said (header + up to 48 printable bytes, digits masked).
 * k219 result: the GPIO/ADC request (reqMask 3, GPIO_FDD_Band_Support_Detection_1..4) answered and taken; the modem
 * went on to RF init and asserted in mcu/l1/mml1/mml1_rf/src/mmrf/gen99/mml1_rf_error_check.c 211 (0x1 0xf): no
 * board/band variant, since every pin said "not found".
 *
 * k220 (lapismodem_state=9): k219 with the band-detect pins answered as Android does: DT gpio_usage_mapping maps
 * them to GPIO 190..193 (md view id = the same numbers), and Android reads them as 0, 0, 1, 0 (inputs, mode 0;
 * device/captures/lapis_android_md_band_gpio_2026-12-13.txt). Other pin names keep "not found".
 * k220 result: band pins taken; next RPC 0x4014 IPC_RPC_AMMS_DRDI_CONTROL (188 bytes), answered FS_NO_OP; assert in
 * mcu/service/sys_svc/dsmgr/src/dmmgr_amms_v2.c 579 (0xfffffc17). On Android a userspace daemon (vendor ccci_rpcd)
 * serves it; its protocol, from its code: request (188 bytes) [0] cmd (1 INIT, 2 COPY), [1] seq id, [4] version (INIT:
 * must be 3) / last flag (COPY), [5] set count (INIT, at most 15); INIT: (start, size) pairs at +8, each start+size
 * within the md1drdi image; COPY: (src, dst, len) triples at +8 for the INIT's count, len <= 0x10000: md1drdi[src..]
 * into the DRDI SMEM (MD 0x40116000 = AP 0x8c116000, 64 KB) at dst. md1drdi is the modem partition's section at
 * 0x3505900 (+0x200 header), 0x819460 bytes. Reply: ret (4 bytes) + an 8-byte result: [0] status (0 ok, 0xff fail,
 * 0xfe bad range), [1] seq id, [4] 3 after INIT.
 *
 * k221 (lapismodem_state=10): k220, with AMMS INIT answered as ccci_rpcd does and COPY said in full (its ranges) and
 * answered "copy fail" (0xff): the bytes are not on iOS yet.
 * k221 result: INIT 9 sets (start/size pairs; the last flag word at +0x80..), answer taken; COPY seq 2 asked one set
 * (6: src 0xc9960 dst 0 len 0x10000, last 0); "copy fail" -> assert dmmgr_amms_v2.c 303 0xff.
 *
 * k222 (lapismodem_state=11): COPY done as ccci_rpcd does: each set with a length is read from UFS (READ only, via
 * ufshc_read, LUN 2: modem_a begins at 4 KiB block 1392640; md1drdi data at +0x3505b00) into a kernel buffer and
 * written word by word into the DRDI SMEM (AP 0x8c116000 + dst); status 0, [4] = 0 if last else 0xff.
 * k222 result: all 28 COPY requests answered (sets 6, 7, 8, 5 in 64 KB pieces, then 0..4 with last 1), but the bytes
 * were wrong: sysfs "start" counts 512-byte sectors, so modem_a begins at byte 1392640 * 512 = 0x2a800000, not
 * * 4096. The modem took them and then asserted in digrf_platform/md99/src/digrf_iomux.c 763.
 *
 * k223 (lapismodem_state=12): k222 at the right offset, and the md1drdi section header (magic 0x58881688, name
 * "md1drdi", size 0x819460) checked on UFS before the first copy; no copy if it does not match.
 * k223 result: header ok, set 6 words as expected; RF init passed; 26 GET_EINT_ATTR RPCs; then the first NVRAM file
 * system request on q4 (ch 14 CCCI_FS_RX, "X:\nv_config..."), unanswered -> assert ccismcore_ccci.c 2066 0x4.
 * Android serves it in ccci_mdinit (md_fsd v2.3, from /mnt/vendor/nvdata/md, protect_f/md, protect_s/md; 479 files).
 * Its op ids: 0x1001 OPEN, 1002 SEEK, 1003 READ, 1004 WRITE, 1005 CLOSE, 1006 CLOSEALL, 1007 CREATEDIR, 1008
 * REMOVEDIR, 1009 GETFILESIZE, 100A GETFOLDERSIZE, 100B RENAME, 100C MOVE, 100D COUNT, 100E GETDISKINFO, 100F
 * DELETE, 1010/1011 GET/SETATTRIBUTES, 1012-1014 FINDFIRST/NEXT/CLOSE, 1017 SHUTDOWN, 1018 XDELETE, 101A GETDRIVE,
 * 101B GETCLUSTERSIZE, 101D-1020 OTP, 1022 CMPT_READ, 1023 BIN_REGION_ACCESS, 1024 CMPT_WRITE. Reply header: the
 * request's with data[0] bit 31 cleared and data[1] = length.
 *
 * k224 (lapismodem_state=13): k223, and each FS request said in full (op, args, paths) and answered as a probe with
 * one 4-byte argument -9 (FS_FILE_NOT_FOUND) on ch 15 (CCCI_FS_TX), q4. Nothing is written anywhere.
 * k224 result: the reply form is taken (25 requests); OPEN Z:\NVRAM "not found" -> assert nvram dev_fs.c 234.
 *
 * k225 (lapismodem_state=14): the file system served from the phone's own ext4 partitions on UFS, read only
 * (lapis_nvfs.h; checked on the PC: all 437 files byte-identical to Android's). Request args: [len][data, 4-aligned].
 * Replies (md_fsd's): OPEN(path, flags) [ret]; SEEK(h, off, whence) [ret]; READ(h, len) [ret][n][data]; WRITE(h,
 * data, len) [ret][n] (kept in RAM); CLOSE/CLOSEALL/FINDCLOSE [ret]; GETFILESIZE(h) [ret][size]; GETATTRIBUTES(path)
 * [attr]; FINDFIRST(pattern, attr, mask, maxlen) / FINDNEXT(h, maxlen) [ret][52-byte DOS entry][UTF-16 name];
 * CREATEDIR / DELETE: 0, nothing done. The rest (CMPT_READ/WRITE 0x1022/0x1024, 0x1021, ...) still -9.
 * k225 result: volumes found (md inode 12 on all three, md_cmn 179); OPEN Z:\NVRAM (0x900) -> handle 1; FAT log
 * created in RAM; but 0x1021 on Z:\NVRAM\NVD_IMEI\NV01_000 answered -9 and the modem asserted dev_fs.c 234 again.
 * 0x1021 is md_fsd's RESTORE: NVM_RestoreFromBinRegion_OneFile (libnvram) copies the file back from the
 * nvram bin region ("try to RS file", "RS %s PASS", "Restore Fail").
 *
 * k226 (lapismodem_state=15): RESTORE(path, ...) answered 0 ("RS PASS") when the file exists (it is left as it is;
 * nothing is restored or written), FS_FILE_NOT_FOUND if not.
 * k226 result: RESTORE answered 0, same assert (dev_fs.c 234 0x101 0xffffffff): no NVRAM file read yet. Likely the
 * 19 CMPT_WRITEs answered with one argument where md_fsd sends three.
 *
 * k227 (lapismodem_state=16): CMPT_WRITE (0x1024) and CMPT_READ (0x1022) as md_fsd does them. Request arg1 (44
 * bytes): +0 op bits (1 OPEN, 2 GETSIZE, 4 SEEK, 8 READ, 0x20 WRITE, 0x10 CLOSE), +0xc open flags; WRITE: +0x10
 * offset, +0x14 whence, +0x1c length, +0x20 handle (< 0: open the path); READ: +0x14 offset, +0x18 whence, +0x20
 * length, +0x28 handle. Replies: WRITE [8]{done bits, err}[4]{handle}[4]{written}; READ [8]{done bits, err}
 * [4]{file size}[4]{read}[read]{data}. Writes go to RAM.
 * k227 result: replies taken, but every write failed -18 in the RAM overlay (a 512 KB allocation per file), and the
 * modem opens a new handle for each CMPT_WRITE (bits 0x25 leave it open). Same assert.
 *
 * k228 (lapismodem_state=17): overlays sized to the file and grown (to 4 MB), failure reasons said; 64 handles, the
 * oldest taken back when they run out; a CMPT request that fails after its OPEN closes that handle.
 * k228 result: all FS requests now succeed, same assert. Android's own nv_boot_trace (the modem's log) shows the same
 * requests up to RESTORE, then OPEN Z:\FACTORY99244B9C.log and Z:\NVRAM\NVD_DATA\ and CMPT_READs of BITMAP,
 * NV0S_000, NV01_000; under iOS the modem asks Z:\FAT99244B9C.log and Z:\NVRAM instead. Those names come from its
 * raw-entity table (BITMAP, FAT, FILELIST, ..., FACTORY), which goes through the NVRAM cache in shared memory
 * (runtime data feature 36). Under iOS that memory still holds what Android's modem left there (warm reboot).
 *
 * k229 (lapismodem_state=18): before the start call, the NVRAM cache region said (how much is not zero) and zeroed.
 * k229 result: it held 55386 nonzero words (header ffffffff ffff0000 48d80240 48ef27c0 00172580 ...); zeroed, the
 * modem still took the FAT path and asserted the same way.
 *
 * k230 (lapismodem_state=19): k229, and the text the modem writes into its own logs (Z:\nv_boot_trace,
 * X:\nv_mini_dump) said line by line (runs of 6+ digits masked) -- its own account of what it does and why.
 * k230 result: the modem's log shows EVERY reply taken as -1001 after ~11000 ticks (Android: OPEN ~960). md_fsd
 * builds the reply op word as (request op | 0xffff0000); ours carried the bare op, so none matched.
 *
 * k231 (lapismodem_state=20): k230 with the reply op word = op | 0xffff0000.
 * k231 result: replies accepted (OPEN -9 seen as -9, the modem now goes the Android way: FACTORY log, NVD_DATA).
 * It then asks two ops not served yet: 0x1026 (FS_CCCI_CMPT_Read_EX: the CMPT_READ request, 48 bytes, same fields)
 * and 0x100C MOVE (src, dst, flags 0x10001 = copy + overwrite); both got -9 -> -1001 -> assert lid_error_handle 228.
 *
 * k232 (lapismodem_state=21): 0x1026 answered as md_fsd does: [8]{done, err} [4]{size} [4]{n} [n]{data}
 * [4]{handle, or the open error}; MOVE done as a copy into a RAM file (overwrite), KILL flag (2) removes nothing.
 * k232 result: READ_EX and MOVE work (MT00_001, DEV_INFO, MTBT_000, BITMAP, NV0S/NV01_000, MC00_008 read; boot
 * count bt:1499 read from NVRAM). Requests longer than one packet (CMPT_WRITE Z:\BITMAP, ~8 KB) come split: data[0]
 * bit 31 = more follow; we served the pieces apart -> -1001 -> assert lid_error_handle.c 116.
 *
 * k233 (lapismodem_state=22): split FS requests joined as md_fsd does: the first piece whole; each later piece
 * minus its 16-byte header and the op word after it (20 bytes) appended; the last piece's header put in front.
 * k233 result: NVRAM part passes (BITMAP written, MC00..MC10 read + moved, no NVRAM assert). Then a 16 KB READ_EX
 * (NVD_DATA\MC04_012): our one 0x4040-byte reply -> assert ccismcore_ccci.c 869 0x4040 0xe00 0x4 (q4 max 0xe00).
 *
 * k234 (lapismodem_state=23): replies over 0xd94 bytes split as md_fsd does: each piece = header (data[0] bit 31
 * while more follow, data[1] = piece length) + the op word + up to 0xd80 bytes of the rest.
 * k234 result: the 16 KB reply went in 5 pieces; the modem took piece 1 (seq 0x35) and asserted on piece 2:
 * nccci ccci_error_code.c 168 0x201 0xf 0x36 (ch 15, seq 0x36; the AP driver has "MD found wrong sequence number").
 * Android's md_ccif_op_send_skb (ccci_ccif.ko): seq = per-channel count | 0x80000000 (assert bit), but for ch 0x21
 * (RPC) and 0xf (FS) the assert bit is cleared while the modem is not READY (state 3) -- no seq check at boot.
 *
 * k235 (lapismodem_state=24): FS replies (ch 15) sent with the assert bit clear, as Android does before READY.
 * k235 result: NO ASSERT. ~1600 FS requests served (NVRAM, CALIBRAT, MC files moved X->Y), then the modem's boot-ready
 * control message (ch 0: ffffffff 00000000 = MD_NORMAL_BOOT), ch 2/4/59/200 messages and "+EIND: 128" twice on
 * ch 10 (ttyC0 = AT port: rx ch 10, tx ch 12, q5); quiet from ~12 s on.
 *
 * k236 (lapismodem_state=25): at 30 s on, read-only AT commands on ttyC0 (AT, AT+CGMR, AT+CFUN?, AT+CPIN?; nothing
 * that turns the radio on), and the AT port's text said in full (runs of 6+ digits masked).
 * k236 result: AT OK; CGMR MOLY.NR17.R1.MP5.TC8.PR2.SP.V5.P55; CFUN 4; CPIN? ERROR.
 *
 * k237 (lapismodem_state=26): SIM status: AT+CMEE=1 (numbered errors), CPIN?, ESIMS?, EUSIM?, ESLOTSINFO?, CFUN?,
 * then CPIN? again at 50 s. Still nothing that turns the radio on.
 * k237 result: CPIN? +CME ERROR: 14 (SIM busy), ESIMS: 255, EUSIM: 0, 2, ESLOTSINFO both slots busy, CFUN 4. The
 * modem had asked RPC 0x4002 (GET_TDD_GPIO_NUM) for GPIO_SIM1/2_HOT_PLUG, _SIO, _SCLK, _SRST and got "not handled".
 *
 * k238 (lapismodem_state=27): 0x4002 answered as ccci_md_all.ko rpc_msg_handler does: [ret 0][pin], -5 if unknown;
 * pins from Android's /proc/device-tree/gpio (SIM1 hot plug 46, SCLK 83, SRST 84, SIO 85; SIM2 47, 86, 87, 88;
 * band detect 190..193).
 * k238 result: all 8 pins answered; SIM still busy (same answers). On Android the SIM pins are unclaimed by Linux and
 * in mode 1 (set by preloader/LK; debugfs "pins": 046 1001001111, 083 1000011110, 085 1001011111).
 *
 * k239 (lapismodem_state=28): SIM pin registers read under iOS (MODE 0x10005350/3a0/3b0, DIN 0x10005210/220; read
 * only) and more read-form AT queries: ESIMPOWER?, EBOOT?, ESIMTRAY?, ESIMEXIST?, ESIMMAP?, EFUN?, CPIN? at 50 s.
 * k239 result: SIM pins in mode 1 under iOS too (same as Android); ESIMPOWER? CME 10 (not inserted), ESIMEXIST 255,
 * EFUN 0, CPIN CME 14. Android's modem on ttyC0: EFUN 1, CFUN 1, ESIMPOWER 11, ESIMS 1, ESIMEXIST 1, CPIN READY.
 * Android's /proc/ccci_dump: the modem runs its SIM hot-plug EINT setup (second RPC round) 200 ms after the RIL's
 * first MIPC messages, among them NW_SET_RADIO_STATE_REQ (0x0403; names from libmipc.so mipcIdToString).
 *
 * k240 (lapismodem_state=29): AT+EFUN=0 (radio state set to all off, the AT form of that MIPC request), then SIM
 * queries. Nothing turns a radio on.
 * k240 result: EFUN=0 made the modem run its SIM hot-plug EINT setup (types 0,0,1,2,3,4, as Android at 11.7 s), then
 * it wrote Z:\NVRAM\NVD_DATA\LD6G_004; our RAM overlays were all 64 in use ("no free overlay"), the write got -5
 * and the modem asserted (NV_ASSERT ID 0xEF13, lid_error_handle.c).
 *
 * k241 (lapismodem_state=30): 512 RAM overlays, a handle reuses its file's overlay, every overlay and CMPT_WRITE
 * said; then k240's EFUN=0 and SIM queries. Still RAM only.
 * k241 result: SIM READY (ESIMS 1, ESIMPOWER 11, ESIMEXIST 1, CPIN READY); 88 overlays used; EFUN 0, CFUN 4.
 *
 * k242 (lapismodem_state=31), the first radio-on test (the user's OK, 2026-12-13): served for 120 s instead of 60;
 * SIM up as k241, AT+EFUN=1 (SIM1's radio on) at 40 s, registration status only (CREG?/CEREG?/C5GREG? with n=0, so
 * no cell or area ids), COPS?, CSQ, CESQ every second in turn, then AT+EFUN=0 (radio off again) at 112 s.
 * k242 result: registered (CREG/CEREG 0,1, home, AcT 13) from the second poll; CSQ 5-7; EFUN 0 again at 112 s.
 *
 * k243 (lapismodem_state=32), the first call test (the user's OK, 2026-12-13): served 180 s, radio on from 40 s to
 * 172 s; AT+CRC=1 (+CRING) and AT+ECPI (call progress), CLIP off. The user calls the phone: 3 s after the first
 * RING/+CRING, ATA (answer); 15 s later ATH (hang up). No speech path yet. CLCC/CREG/CEREG/CSQ polled every 2 s.
 * k243 result: the call reached the modem (+CLCC: 1,1,4,... = incoming voice call, ringing, ~30 s; the caller heard
 * ringing) but no RING/+CRING/+ECPI came on ttyC0 (the modem sends its call indications elsewhere), so no answer.
 *
 * k244 (lapismodem_state=33): AT+CLCC every second while the radio is on; a "+CLCC: n,1,4," line (incoming, ringing)
 * starts the answer (ATA 2 s later, ATH 15 s after that).
 * k244 result: answered: ATA, +CLCC: 1,1,0 (active) for 15 s, ATH OK. No speech traffic on ccci_aud.
 *
 * k245 (lapismodem_state=34): k244 plus the speech-on message the Android HAL sends (audio.primary.mt6878.so,
 * SpeechDriverNormal::SpeechOnByApplication -> sendPayload(MSG_A2M_SPH_ON 0x2F20, type 0x19, sph_info_t 0x80 bytes);
 * wire format from SpeechMessengerNormal::speechMessageToCcciMessage): on ccci_aud (tx ch 5, queue 0) right after
 * ATA, with opendsp 0 (the modem does its own speech enhancement) and no EMI parameters; MSG_A2M_SPH_OFF (0x2F21,
 * mailbox) 1 s before ATH. Every ccci_aud packet from the modem (ch 4) said in hex. The AFE is not touched yet.
 *
 * k246 (lapismodem_state=35): k245 plus read-only data-bearer queries once registered: AT+CGDCONT?, AT+CGACT?,
 * AT+CGPADDR, AT+CGCONTRDP, AT+CGDATA=? at 60-68 s and again (CGACT?, CGCONTRDP) at 120-122 s. Nothing binds a
 * bearer to ccmni (that needs a DPMAIF driver: 0x10014000, v3, hif 2 in the port table).
 *
 * k247 (lapismodem_state=36): k246 plus a read-only DPMAIF clock probe (clk-mt6878-bus.c): infracfg_ao CG3 sta
 * 0x100010c8 bit 26 (ifrao_dpmaif_main) and CG4 sta 0x100010e8 bit 17 (ifrao_dpmaif_26m), a set bit = gated; and
 * topckgen CLK_CFG_11 0x100000c0 bits 16-18 (dpmaif_main mux) and bit 23 (its pdn). At 0 s, 30 s and 70 s. No
 * DPMAIF register is read (a gated block can hang the bus).
 * k247 result: call answered (+CLCC 1,1,4 -> ATA), SPH_ON sent -> modem assert nccci ccci_error_code.c 168
 * (0x201, ch 5, seq 0x100): a wrong channel sequence. DPMAIF clocks on (both gates open, mux 4). Default bearer up
 * (CGCONTRDP gives DNS, MTU 1500); CGACT? empty; CGDATA=? lists only "M-LHIF".
 *
 * k248 (lapismodem_state=37): k247 with the speech channel's sequence from 0 (one counter for ch 5).
 * k248 result: no assert. SPH_ON acked (0xAF20), then RAT INFO (0xAF75, p16 0x8002 / 0x8012) and network codec info
 * (0xAF90, p16 0xc2) from the modem; call active 15 s; SPH_OFF acked (0xAF21). No sound (the AFE was not set).
 *
 * k249 (lapismodem_state=38): k248 plus the call's audio path: lapis_call_audio set at ATA (lapis_sound.c: speakers
 * and microphone up, PCM_1 on, mic -> modem and modem -> speakers routed in the AFE, no DSP), cleared at ATH. Needs
 * lapissound=1 lapismic=2 (the normal iOS boot-args).
 * k249 result: the caller's voice is heard on the iOS phone's speakers (downlink works, direct AFE route); the far end
 * hears crackle (uplink): mic channel 1 live (peak24 5k-29k), channel 2 was routed too and is not a configured mic.
 *
 * k250 (lapismodem_state=39): k249 with ADDA_UL_CH1 to both PCM_1_PB channels; channel 2's level logged.
 * k250 result: still crackle at the far end; mic channel 2 is live and louder than channel 1 (>100000 vs 4000-6000).
 *
 * k251 (lapismodem_state=40): k250 with a 34 s call in four 8 s phases (lapis_call_mode): 1-9 s no microphone,
 * 9-17 s channel 1, 17-25 s channel 2, 25-33 s channel 2 with the speakers' route off. The caller says which phase
 * crackles. Result: the far end heard crackle already in the no-microphone phase, then the voice over it.
 * So the noise is the PCM link, not the mic. Android's call also runs PCM_0 as clock master (0xc0 = 0x9f) and
 * AUDIO_ENGEN_CON0 = 0xb; we had neither.
 * k252 (lapismodem_state=41): k251 with PCM_0 on as master + ENGEN 0xb during the call, phases: no mic, Android's
 * two channels (CH1 -> PB_CH1, CH2 -> PB_CH2), the same with the speakers off, again; AFE_PCM_INTF_MON each second.
 * Result: no crackle, the call is clear both ways. PCM_0 as clock master was the fix.
 * k253 (lapismodem_state=42, modem_normal): normal calls. The radio stays on, AT+CLCC each second, a ringing call is
 * answered after 2 s with the call audio (mode 4), and it lasts until the other side hangs up (no call listed or
 * NO CARRIER; safety ATH at 60 min); then it waits for the next call. Idle CLCC/RX chatter is not logged.
 */
extern volatile int lapis_call_mode;
extern volatile int lapis_ear_gain;
extern volatile int lapis_call_audio;
extern volatile int lapis_call_speaker;         /* k261: lapis_sound.c; 0 = the earpiece (top amp only) */
#include <pexpert/pexpert.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <sys/systm.h>
#include <machine/machine_routines.h>
#include <kern/kalloc.h>
#include "ufshc.h"

static int
nvfs_ufs_read(uint64_t off, uint8_t *dst, uint64_t len)
{
	return ufshc_read(2, off, dst, len);
}
#define NVFS_READ       nvfs_ufs_read
#define NVFS_SAY        printf
#define NVFS_ALLOC(n)   kalloc_data((n), Z_WAITOK)
#define NVFS_FREE(p, n) kfree_data((p), (n))
#include "lapis_nvfs.h"
#include <sys/sysctl.h>

extern bool hakios_audio_volume(uint32_t *below, bool *muted, uint32_t *generation);
/*
 * k261: the call's level follows iOS's volume and the route: MSG_A2M_SPH_DL_DIGIT_VOLUME (0x2F00; MTK's speech driver,
 * SetDownlinkGain((-1 * degradeDb) << 2): quarter dB, negative = quieter) = -(iOS's volume below full, from the HAL,
 * capped at 40 dB) - (lapiscall_rcv_db, default 6, on the earpiece). Sent when it changes, at most every 100 ms.
 */
static int call_rcv_db = 6, call_dl_gain_sent = 1;
static int call_ul_db = 24, call_ul_gain_sent = 1;     /* k300 (k304: 24, was 18) */
static int call_enh = 1;                                /* k302 */
/*
 * k306: which microphones reach the modem, per call, to find the echo: call 1, 4, 7.. = both (mode 4, as Android),
 * call 2, 5.. = mic channel 1 only (mode 1), call 3, 6.. = mic channel 2 only (mode 2). The modem's echo canceller
 * may take channel 2 (the top mic, next to the earpiece) as the main one. lapiscall_echo=N: mode N for every call.
 */
/*
 * k312: the speech rate in SPH_ON's info[2] (0 8 kHz, 1 16, 2 32, 3 48 kHz). The PCM link runs at 48 kHz (mode B,
 * as Android); told 8 kHz the modem may hold each sample 6 times: a buzz on the voice only (k310/k311: the buzz is in
 * the call signal and comes with the other side's voice). Per call: 1st 48 kHz, 2nd 16 kHz, 3rd 8 kHz (as before),
 * repeating; lapissph_rate=N fixes it.
 */
static int sph_rate_fixed = 3, sph_rate_now = 3;  /* k313: 48 kHz always (k312: clear, no buzz); -1 = cycle */

static int
call_sph_rate(int n)
{
	static const int rates[3] = { 3, 1, 0 };

	return sph_rate_fixed >= 0 ? sph_rate_fixed : rates[(n > 0 ? n - 1 : 0) % 3];
}

static int call_echo_fixed = 6;         /* k315: both mics in Android's order (k314: no echo with either; user: both); -1: 2/6 per call, -2: 4/1/2 */

/* k309: the earpiece amp's gain per call (call 1 0xa0 = as before, 2 = 0x80, 3 = 0x60, repeating); lapisear_gain=N */
static int ear_gain_fixed = 0xa0;       /* k310: 0xa0 again (k309: no change at 0x80 / 0x60) */
static int buzz_test = 0;       /* k311: off (k310: the buzz went with the modem's sound: it is in the call signal) */

static int
call_ear_gain(int n)
{
	static const int gains[3] = { 0xa0, 0x80, 0x60 };

	return ear_gain_fixed >= 0 ? ear_gain_fixed : gains[(n > 0 ? n - 1 : 0) % 3];
}

static int
call_echo_mode(int n)
{
	static const int modes[3] = { 4, 1, 2 };

	if (call_echo_fixed >= 0) {
		return call_echo_fixed;
	}
	if (call_echo_fixed == -2) {
		return modes[(n > 0 ? n - 1 : 0) % 3];
	}
	/* k314: odd calls mic 2 alone (k307..k313), even calls both mics in Android's order (mode 6) */
	return (n > 0 && n % 2 == 0) ? 6 : 2;
}
/* k262: iOS's call volume (0..100) from libhakios-cell (AVSystemController); -1 = not known, the HAL's volume then.
 * 100 = 0 dB, every point 0.3 dB less (0 = -30 dB) */
static volatile int cell_volume = -1;

static int
call_dl_gain(void)
{
	uint32_t below = 0, gen = 0;
	bool muted = false;
	int q;

	if (!hakios_audio_volume(&below, &muted, &gen)) {
		below = 0;
	}
	q = (int)(below / 2);           /* eighths of a dB -> quarter dB */
	q = q > 160 ? 160 : q;
	if (cell_volume >= 0 && cell_volume <= 100) {
		q = (100 - cell_volume) * 12 / 10;      /* 0.3 dB a point, in quarter dB */
	}
	return -(q + (lapis_call_speaker ? 0 : call_rcv_db * 4));
}

/*
 * k257: calls from iOS's Phone app. callservicesd (libhakios-cell.dylib, device/xnu27-userland/cell.c) writes the
 * number the Phone app dials to hw.cell.dial; the modem thread (normal-call mode, k253) dials it (ATD<n>;) with the
 * call audio on. A dial while a call is up hangs it up (there is no in-call screen yet), as does hw.cell.hangup.
 * hw.cell.state says idle / incoming / dialing / alerting / active (from AT+CLCC). The number is never logged.
 */
static char cell_dial_number[40];
static volatile int cell_dial_pending, cell_hangup_pending;
static volatile int cell_state = -1;   /* -1 idle, else CLCC stat: 0 active, 2 dialing, 3 alerting, 4 incoming */
static uint64_t cell_last_dial_ns;
/* k258: the call screens (libhakios-cell's CallKit provider in callservicesd): it says it is there (hw.cell.ui = 1),
 * then an incoming call waits for its answer (hw.cell.answer) instead of being answered after 2 s; hw.cell.number is
 * the other side's number for the screen; hw.cell.mute takes the microphone off the call */
static char cell_number[40];
static volatile int cell_ui, cell_answer_pending, cell_mute;

SYSCTL_NODE(_hw, OID_AUTO, cell, CTLFLAG_RW | CTLFLAG_LOCKED, 0, "the cellular modem's calls");

/* k263: keypad tones in a call (the call screen's keypad): queued, sent one by one as AT+VTS=<c> */
static char cell_dtmf[32];
static volatile unsigned cell_dtmf_head, cell_dtmf_tail;

static int
sysctl_cell_dtmf SYSCTL_HANDLER_ARGS
{
	char tones[16] = { 0 };
	int error;

	(void)oidp; (void)arg1; (void)arg2;
	error = SYSCTL_OUT(req, "", 1);
	if (error != 0 || req->newptr == USER_ADDR_NULL) {
		return error;
	}
	if (req->newlen == 0 || req->newlen >= sizeof(tones)) {
		return EINVAL;
	}
	error = SYSCTL_IN(req, tones, req->newlen);
	if (error != 0) {
		return error;
	}
	for (size_t i = 0; i < sizeof(tones) && tones[i] != 0; i++) {
		char c = tones[i];

		if (((c >= '0' && c <= '9') || c == '*' || c == '#' || (c >= 'A' && c <= 'D')) &&
		    cell_dtmf_tail - cell_dtmf_head < sizeof(cell_dtmf)) {
			cell_dtmf[cell_dtmf_tail % sizeof(cell_dtmf)] = c;
			cell_dtmf_tail++;
		}
	}
	return 0;
}

static int
sysctl_cell_dial SYSCTL_HANDLER_ARGS
{
	char number[40] = { 0 };
	int error;
	size_t n = 0;
	uint64_t now;

	(void)oidp; (void)arg1; (void)arg2;
	error = SYSCTL_OUT(req, "", 1);
	if (error != 0 || req->newptr == USER_ADDR_NULL) {
		return error;
	}
	if (req->newlen == 0 || req->newlen >= sizeof(number)) {
		return EINVAL;
	}
	error = SYSCTL_IN(req, number, req->newlen);
	if (error != 0) {
		return error;
	}
	for (size_t i = 0; i < sizeof(number) && number[i] != 0; i++) {
		char c = number[i];

		if ((c >= '0' && c <= '9') || c == '+' || c == '*' || c == '#') {
			number[n++] = c;
		}
	}
	number[n] = 0;
	if (n == 0) {
		return EINVAL;
	}
	absolutetime_to_nanoseconds(mach_absolute_time(), &now);
	if (now - cell_last_dial_ns < 3000000000ULL) {
		printf("LAPIS CELL: dial request %llu ms after the last: ignored\n", (now - cell_last_dial_ns) / 1000000);
		return 0;
	}
	cell_last_dial_ns = now;
	if (cell_state >= 0) {
		cell_hangup_pending = 1;
		printf("LAPIS CELL: dial request during a call: hang up\n");
		return 0;
	}
	strlcpy(cell_dial_number, number, sizeof(cell_dial_number));
	cell_dial_pending = 1;
	printf("LAPIS CELL: dial request (%zu characters)\n", n);
	return 0;
}

static int
sysctl_cell_hangup SYSCTL_HANDLER_ARGS
{
	int v = 0, error;

	(void)oidp; (void)arg1; (void)arg2;
	error = sysctl_handle_int(oidp, &v, 0, req);
	if (error == 0 && req->newptr != USER_ADDR_NULL && v != 0) {
		cell_hangup_pending = 1;
		printf("LAPIS CELL: hang-up request\n");
	}
	return error;
}

static int
sysctl_cell_state SYSCTL_HANDLER_ARGS
{
	int st = cell_state;
	const char *text = st < 0 ? "idle" : st == 0 ? "active" : st == 1 ? "held" : st == 2 ? "dialing" : st == 3 ? "alerting" :
	    st == 4 ? "incoming" : st == 5 ? "waiting" : "other";

	(void)oidp; (void)arg1; (void)arg2;
	return SYSCTL_OUT(req, text, strlen(text) + 1);
}

static int
sysctl_cell_number SYSCTL_HANDLER_ARGS
{
	char copy[40];

	(void)oidp; (void)arg1; (void)arg2;
	strlcpy(copy, cell_number, sizeof(copy));
	return SYSCTL_OUT(req, copy, strlen(copy) + 1);
}

static int
sysctl_cell_flag SYSCTL_HANDLER_ARGS
{
	volatile int *flag = (volatile int *)arg1;
	int v = *flag, error;

	(void)arg2;
	error = sysctl_handle_int(oidp, &v, 0, req);
	if (error == 0 && req->newptr != USER_ADDR_NULL) {
		*flag = v;
		printf("LAPIS CELL: %s = %d\n", oidp->oid_name, v);
		if (flag == &cell_mute && lapis_call_audio) {
			lapis_call_mode = v ? 0 : 4;
		}
	}
	return error;
}

SYSCTL_PROC(_hw_cell, OID_AUTO, number, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0,
    sysctl_cell_number, "A", "the other side's number (calls)");
SYSCTL_PROC(_hw_cell, OID_AUTO, ui, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, __DEVOLATILE(int *, &cell_ui),
    0, sysctl_cell_flag, "I", "1: the call screens are there (incoming calls wait for an answer)");
SYSCTL_PROC(_hw_cell, OID_AUTO, answer, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED,
    __DEVOLATILE(int *, &cell_answer_pending), 0, sysctl_cell_flag, "I", "1: answer the ringing call");
SYSCTL_PROC(_hw_cell, OID_AUTO, mute, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, __DEVOLATILE(int *, &cell_mute),
    0, sysctl_cell_flag, "I", "1: the microphone off the call");
SYSCTL_PROC(_hw_cell, OID_AUTO, speaker, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED,
    __DEVOLATILE(int *, &lapis_call_speaker), 0, sysctl_cell_flag, "I", "1: the call on the speakers, 0: the earpiece");
SYSCTL_PROC(_hw_cell, OID_AUTO, volume, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED,
    __DEVOLATILE(int *, &cell_volume), 0, sysctl_cell_flag, "I", "iOS's call volume, 0..100");
SYSCTL_PROC(_hw_cell, OID_AUTO, dtmf, CTLTYPE_STRING | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0,
    sysctl_cell_dtmf, "A", "keypad tones to send in the call");
SYSCTL_PROC(_hw_cell, OID_AUTO, dial, CTLTYPE_STRING | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0,
    sysctl_cell_dial, "A", "a number to dial (from the Phone app)");
SYSCTL_PROC(_hw_cell, OID_AUTO, hangup, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0,
    sysctl_cell_hangup, "I", "1: hang up the call");
SYSCTL_PROC(_hw_cell, OID_AUTO, state, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0,
    sysctl_cell_state, "A", "idle, incoming, dialing, alerting, active");

/*
 * k290: the status bar's signal bars, network type and operator name. The modem thread asks AT+CESQ, AT+COPS? and
 * AT+CSQ every 10 s while no call is up (AT+COPS=3,0 once first: the long alphanumeric operator name); SpringBoard
 * (libhakios-netbar.dylib, device/xnu27-userland/netbar.m) reads hw.cell.net, "<bars 0-4> <type> <name>", type as
 * StatusKit's STStatusBarDataCellularType (0 none, 4 3G, 6 LTE, 10 5G), and publishes it as a status bar override.
 */
static volatile int net_bars = -1, net_act = -1, net_csq = 99, net_rsrp = 255, net_nr_rsrp = 255;
static char net_oper[40];
static volatile int modem_eind;          /* k319: 1 = "+EIND: 128" (modem AT ready) seen */
static int modem_fast, sched_shift;    /* k319: radio schedule moved up to the +EIND; k320: off (the modem went silent ~8 s after) */

static int
net_type(int act)
{
	switch (act) {
	case 0: case 1: case 3: return 3;               /* GSM, GSM compact, EDGE */
	case 2: case 4: case 5: case 6: return 4;       /* UTRAN, HSDPA, HSUPA, HSPA */
	case 7: case 9: return 6;                       /* E-UTRAN (LTE) */
	case 10: case 11: case 12: case 13: return 10;  /* E-UTRAN to 5GCN, NR, NG-RAN, E-UTRA-NR dual connectivity */
	default: return 0;
	}
}

static volatile int cell_data_on;       /* k362: lapis_cell.c (included at the end) defines it */

static int
sysctl_cell_net SYSCTL_HANDLER_ARGS
{
	char text[64];

	(void)oidp; (void)arg1; (void)arg2;
	/* k362: as on an iPhone, no LTE/5G in the status bar while Settings' Cellular Data is off (bars + operator stay) */
	snprintf(text, sizeof(text), "%d %d %s", net_bars < 0 ? 0 : net_bars, net_bars < 0 || !cell_data_on ? 0 : net_type(net_act),
	    net_oper);
	return SYSCTL_OUT(req, text, strlen(text) + 1);
}

SYSCTL_PROC(_hw_cell, OID_AUTO, net, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0,
    sysctl_cell_net, "A", "the status bar: <bars 0-4> <StatusKit cellular type> <operator name>");

extern vm_offset_t ml_io_map(vm_offset_t, vm_size_t);
extern vm_offset_t ml_io_map_wcomb(vm_offset_t, vm_size_t);

#define LAPIS_SIP_CCCI_CONTROL  0xc2000505ULL
#define LAPIS_MD_POWER_CONFIG   6
#define LAPIS_MD_KERNEL_BOOT_UP 0
#define LAPIS_MD_CHECK_FLAG     2
#define LAPIS_MD_CHECK_DONE     3
#define LAPIS_MD_BOOT_STATUS    4
#define LAPIS_MD_FLIGHT_MODE_SET 7

struct lapis_smc_res {
	uint64_t a0, a1, a2, a3;
};

static void
ccci_smc(uint64_t req, uint64_t sub, struct lapis_smc_res *res)
{
	register uint64_t x0 __asm__("x0") = LAPIS_SIP_CCCI_CONTROL;
	register uint64_t x1 __asm__("x1") = req;
	register uint64_t x2 __asm__("x2") = sub;
	register uint64_t x3 __asm__("x3") = 0;
	register uint64_t x4 __asm__("x4") = 0;
	register uint64_t x5 __asm__("x5") = 0;
	register uint64_t x6 __asm__("x6") = 0;
	register uint64_t x7 __asm__("x7") = 0;
	__asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3),
	    "+r"(x4), "+r"(x5), "+r"(x6), "+r"(x7) : :
	    "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
	res->a0 = x0;
	res->a1 = x1;
	res->a2 = x2;
	res->a3 = x3;
}

static void
ask(const char *what, uint64_t sub)
{
	struct lapis_smc_res r;

	printf("LAPIS MODEM STATE: asking ATF %s\n", what);
	ccci_smc(LAPIS_MD_POWER_CONFIG, sub, &r);
	printf("LAPIS MODEM STATE: %s -> a0=%#llx a1=%#llx a2=%#llx a3=%#llx\n", what, r.a0, r.a1, r.a2, r.a3);
}

static void
modem_boot_thread(void)
{
	struct lapis_smc_res r, last = { ~0ULL, ~0ULL, ~0ULL, ~0ULL };

	delay_for_interval(20, NSEC_PER_SEC);
	ask("MD_CHECK_DONE (0 = BROM pass)", LAPIS_MD_CHECK_DONE);
	ccci_smc(LAPIS_MD_POWER_CONFIG, LAPIS_MD_BOOT_STATUS, &r);
	printf("LAPIS MODEM BOOT: before: boot_ret=%#llx status_0=%#llx status_1=%#llx\n", r.a0, r.a1, r.a2);
	if ((uint32_t)r.a1 != 0x544300f0U) {
		printf("LAPIS MODEM BOOT: not the 0x544300F0 k212 saw: no start call\n");
		return;
	}
	printf("LAPIS MODEM BOOT: MD_KERNEL_BOOT_UP (set MD boot slave), as Android's md_cd_let_md_go\n");
	ccci_smc(LAPIS_MD_POWER_CONFIG, LAPIS_MD_KERNEL_BOOT_UP, &r);
	printf("LAPIS MODEM BOOT: answered: ret=%#llx boot_status_0=%#llx boot_status_1=%#llx boot_slave=%#llx\n",
	    r.a0, r.a1, r.a2, r.a3);
	for (int s = 0; s <= 60; s++) {
		ccci_smc(LAPIS_MD_POWER_CONFIG, LAPIS_MD_BOOT_STATUS, &r);
		if (r.a0 != last.a0 || r.a1 != last.a1 || r.a2 != last.a2 || s == 60) {
			printf("LAPIS MODEM BOOT: +%d s: boot_ret=%#llx status_0=%#llx status_1=%#llx%s\n", s, r.a0, r.a1, r.a2,
			    (uint32_t)r.a1 == 0x544300f1U ? " (booted)" : "");
			last = r;
		}
		delay_for_interval(1, NSEC_PER_SEC);
	}
	ask("MD_CHECK_FLAG", LAPIS_MD_CHECK_FLAG);
	printf("LAPIS MODEM BOOT: done\n");
}

static volatile uint32_t *
reg_map(uint64_t pa)
{
	return (volatile uint32_t *)ml_io_map(pa & ~0xfffULL, 0x1000) + ((pa & 0xfff) / 4);
}

/* wait (1 s at most) for (*r & mask) == want; the value at the end */
static uint32_t
wait_bits(volatile uint32_t *r, uint32_t mask, uint32_t want, const char *what)
{
	uint32_t v = 0;

	for (int i = 0; i < 100000; i++) {
		v = *r;
		if ((v & mask) == want) {
			return v;
		}
		delay(10);
	}
	printf("LAPIS MODEM POWER: %s: timed out, %#x (mask %#x, want %#x)\n", what, v, mask, want);
	return v;
}

static int modem_dpmaif;
/*
 * k336: recovery for the DPMAIF UL stall (k287-k335: the UL engine wedges at random under load, no AP-side change removed
 * it; the AP-side reset alone made the modem assert, k300). After 3 stall events with no call: en1 down, DPMAIF
 * arbitration off, the modem powered off, DPMAIF reset while it is off (Android's drv3_hw_reset_v1), the modem booted
 * again and the whole bring-up run again (handshake, SIM, radio, data). At most lapismodem_restart=N per boot (3; 0 = off).
 */
static volatile int md_restart_want;
static int md_restarting;
static unsigned md_restarts, md_restart_max = 0, md_restart_base;    /* k339: 0 = off (user: no restarts; k338: 10) */
static void md_dp_reset_while_off(void);
static int modem_booted, modem_quick, modem_rings, modem_nvcache_clear, modem_at, modem_sim, modem_gpionum, modem_sim2, modem_efun0, modem_ovl512, modem_radio, modem_call, modem_sph, modem_data, modem_dpprobe, modem_callaudio, modem_phases, modem_normal, modem_quiet;


/* gen98+ CCIF queues (ccci_hif_ccif.c rx/tx_queue_buffer_size_up_98, rx/tx_exp_buffer_size_up_95), KB */
static const uint16_t q_rx[16] = { 80, 80, 40, 80, 20, 20, 48, 0, 8, 16 }, q_tx[16] = { 128, 40, 8, 40, 20, 20, 48, 0, 8, 16 };
static const uint16_t qe_rx[16] = { 12, 32, 8, 0, 0, 0, 8 }, qe_tx[16] = { 12, 32, 8, 0, 0, 0, 8 };

static uint32_t
ring_off(const uint16_t *rx, const uint16_t *tx, int q)
{
	uint32_t o = 0;

	for (int i = 0; i < q; i++) {
		o += 40 + (rx[i] + tx[i]) * 1024u;
	}
	return o;
}

static void
format_rings(uint64_t pa, uint32_t area, const uint16_t *rx, const uint16_t *tx, const char *what)
{
	volatile uint32_t *b = (volatile uint32_t *)ml_io_map(pa, (area + 0xfff) & ~0xfffu);

	for (uint32_t i = 0; i < area / 4; i++) {
		b[i] = 0;
	}
	for (int q = 0; q < 16; q++) {
		uint32_t len = 40 + (rx[q] + tx[q]) * 1024u, o = ring_off(rx, tx, q) / 4;

		b[o] = 0xee0000eeU; b[o + 1] = 0xee0000eeU;
		b[o + 2] = 0; b[o + 3] = 0; b[o + 4] = rx[q] * 1024u;
		b[o + 5] = 0; b[o + 6] = 0; b[o + 7] = tx[q] * 1024u;
		b[o + len / 4 - 1] = 0xff0000ffU; b[o + len / 4 - 2] = 0xff0000ffU;
	}
	printf("LAPIS RING: %s at %#llx formatted: %#x bytes used of %#x; q0 %08x %08x %x/%x/%x\n", what, pa,
	    ring_off(rx, tx, 16), area, b[0], b[1], b[2], b[3], b[4]);
}

static volatile uint32_t *ccif_clocks_and_map(void);

static void
modem_prepare_rings(void)
{
	volatile uint32_t *ccif = ccif_clocks_and_map();

	format_rings(0x8c043000, 0xb4280, q_rx, q_tx, "normal rings (MD 0x40043000)");
	format_rings(0x8c0f7400, 0x1e400, qe_rx, qe_tx, "exception rings (MD 0x400f7400)");
	for (int i = 0; i < 0x200 / 4; i++) {
		ccif[0x40 + i] = 0;
	}
	printf("LAPIS RING: CCIF SRAM zeroed; RCHNUM %#x BUSY %#x\n", ccif[4], ccif[1]);
	if (modem_nvcache_clear) {
		/* k229: the NVRAM cache (runtime data feature 36: MD 0x48d80000 = AP 0x88d80000, 0x1727c0) said, then zeroed */
		volatile uint32_t *nc = (volatile uint32_t *)ml_io_map(0x88d80000, 0x173000);
		uint32_t nz = 0, first = ~0u;

		for (uint32_t i = 0; i < 0x1727c0 / 4; i++) {
			if (nc[i] != 0) {
				nz++;
				if (first == ~0u) {
					first = i * 4;
				}
			}
		}
		printf("LAPIS NVCACHE: before: %u nonzero words of %u (first at +%#x); +0: %08x %08x %08x %08x %08x %08x %08x %08x\n",
		    nz, 0x1727c0 / 4, first, nc[0], nc[1], nc[2], nc[3], nc[4], nc[5], nc[6], nc[7]);
		for (uint32_t i = 0; i < 0x1727c0 / 4; i++) {
			nc[i] = 0;
		}
		__asm__ volatile ("dsb sy" ::: "memory");
		printf("LAPIS NVCACHE: zeroed (word 0 now %08x)\n", nc[0]);
	}
}

static void
say_rx_ring(int q)
{
	uint32_t o = ring_off(q_rx, q_tx, q);
	volatile uint32_t *b = (volatile uint32_t *)ml_io_map(0x8c043000 + (o & ~0xfffu), 0x2000 + q_rx[q] * 1024u) +
	    (o & 0xfff) / 4;
	uint32_t rd = b[2], wr = b[3], len = b[4];
	volatile uint32_t *m = b + 8 + (rd < len ? rd : 0) / 4;

	printf("LAPIS RING: q%d rx read %#x write %#x length %#x; at read: %08x %08x %08x %08x\n", q, rd, wr, len, m[0], m[1],
	    m[2], m[3]);
}

/*
 * k347: k346 wrote ARB0 0xf0f before the modem started, but the modem's copy still came out 0 (ARB0 back to 0 with
 * every ARB1 -> 0x1). Where it is cleared: ARB0 (AO UL +0x1c) said at each step of the modem boot and on every change
 * until DPMAIF is started (at most 40 changes). Read only when ifrao_dpmaif_main is open (CG3 bit 26 clear).
 */
static int arb_watch_on = 1;    /* lapisdp_arbwatch */
static void
arb_watch(const char *where, int force)
{
	static volatile uint32_t *ifr, *ao;
	static uint32_t last = ~0u;
	static unsigned said;
	uint32_t cg3, v;

	if (!arb_watch_on) {
		return;
	}
	if (ao == NULL) {
		ifr = reg_map(0x10001000);
		ao = reg_map(0x10014000);
	}
	cg3 = ifr[0xc8 / 4];
	if ((cg3 >> 26) & 1) {
		if (force) {
			printf("LAPIS DPMAIF: k347: ARB0 at %s: dpmaif_main gated (CG3 %#x): not read\n", where, cg3);
		}
		return;
	}
	v = ao[0x1c / 4];
	if (force || (v != last && said < 40)) {
		if (!force) {
			said++;
		}
		printf("LAPIS DPMAIF: k347: ARB0 at %s: %#x (was %#x); AO UL +0 %#x +4 %#x +8 %#x +c %#x\n", where, v, last,
		    ao[0], ao[1], ao[2], ao[3]);
	}
	last = v;
}

static int md_arb_preboot = 1;  /* k346: ARB0 0xf0f before the modem starts (lapisdp_arbpre) */
static void
modem_power_cycle_and_boot(void)
{
	volatile uint32_t *ifr = reg_map(0x10001000), *nemi = reg_map(0x10270000);
	volatile uint32_t *pwr = reg_map(0x1c001e00), *iso = reg_map(0x1c001f24), *ck = reg_map(0x10000000);
	struct lapis_smc_res r, last = { ~0ULL, ~0ULL, ~0ULL, ~0ULL };

#define SAY_REGS(when) printf("LAPIS MODEM POWER: %s: MD_PWR_CON %#x ISO %#x CLK_MODE %#x ifr 0xc4c %#x 0xc5c %#x nemi 0x8c %#x\n", \
	    when, *pwr, *iso, *ck, ifr[0xc4c / 4], ifr[0xc5c / 4], nemi[0x8c / 4])
	delay_for_interval(20, NSEC_PER_SEC);
	ccci_smc(LAPIS_MD_POWER_CONFIG, LAPIS_MD_BOOT_STATUS, &r);
	printf("LAPIS MODEM POWER: before: boot_ret=%#llx status_0=%#llx status_1=%#llx\n", r.a0, r.a1, r.a2);
	SAY_REGS("before");
	if (md_restarting && (*pwr & (1u << 30)) != 0) {
		printf("LAPIS MODEM POWER: k336: restart %u: the running modem is powered off and booted again\n", md_restarts);
		modem_booted = 0;
	} else if ((uint32_t)r.a1 != 0x544300f0U || (*pwr & (1u << 30)) == 0) {
		printf("LAPIS MODEM POWER: not as k212/k213 saw it (status F0, power on): nothing done\n");
		return;
	}
	/* off */
	ifr[0xc54 / 4] = 1u << 9;
	wait_bits(&ifr[0xc5c / 4], 1u << 9, 1u << 9, "bus protect infra 1 on");
	ifr[0xc44 / 4] = 1u << 11;
	wait_bits(&ifr[0xc4c / 4], 1u << 11, 1u << 11, "bus protect infra 0 on");
	nemi[0x84 / 4] = 0xc0;
	wait_bits(&nemi[0x8c / 4], 0xc0, 0xc0, "bus protect nemi on");
	*pwr = *pwr & ~(1u << 2);
	wait_bits(pwr, 1u << 30, 0, "PWR_ACK off");
	*iso = *iso | 0x3;
	delay(4000);
	SAY_REGS("off");
	if (md_restarting) {
		md_dp_reset_while_off();
	}
	ccci_smc(LAPIS_MD_FLIGHT_MODE_SET, 1, &r);
	printf("LAPIS MODEM POWER: flight mode on: %#llx %#llx %#llx %#llx\n", r.a0, r.a1, r.a2, r.a3);
	*ck = *ck | 0x300;
	printf("LAPIS MODEM POWER: md1_clk_mod = %#x\n", *ck);
	/* on */
	*ck = *ck & ~0x300u;
	printf("LAPIS MODEM POWER: md1_clk_mod = %#x\n", *ck);
	ccci_smc(LAPIS_MD_FLIGHT_MODE_SET, 0, &r);
	printf("LAPIS MODEM POWER: flight mode off: %#llx %#llx %#llx %#llx\n", r.a0, r.a1, r.a2, r.a3);
	*iso = *iso & ~0x3u;
	*pwr = *pwr | (1u << 2);
	wait_bits(pwr, 1u << 30, 1u << 30, "PWR_ACK on");
	nemi[0x88 / 4] = 0xc0;
	wait_bits(&nemi[0x8c / 4], 0xc0, 0, "bus protect nemi off");
	ifr[0xc48 / 4] = 1u << 11;
	wait_bits(&ifr[0xc4c / 4], 1u << 11, 0, "bus protect infra 0 off");
	ifr[0xc58 / 4] = 1u << 9;
	wait_bits(&ifr[0xc5c / 4], 1u << 9, 0, "bus protect infra 1 off");
	SAY_REGS("on");
	if (modem_rings) {
		modem_prepare_rings();
	}
	if (md_arb_preboot) {
		/*
		 * k346: the modem reads UL_CHNL_ARB0 (AO UL +0x1c, MD view 0xc001401c) ONCE, in lhifcore_task_init, into
		 * its own copy (P53 ELF, nanoMIPS: lw 0xc001401c -> swpc 0x25e82190), and from then on WRITES that copy
		 * back over the register: lhif_drv_ul_enable (every UL wake-up) and lhif_drv_en_dpmaif_ulq0_que (|9 /
		 * &~9, its flow control of rdy q0/q3). Android starts DPMAIF before the modem (ccci_fsm: BOOT_WAITING_FOR_HS1
		 * -> ccci_hif_start(DPMAIF) -> ARB0 rdy|arb for txq0-3 = 0xf0f, then ccci_md_start), so the modem's copy is
		 * 0xf0f. We set DPMAIF up after the PDN (k279): the modem's copy was 0 and each of its writes wiped our
		 * queues' arbitration bits (ARB0 back to 0 a few ms after every re-arm, k340): the UL stall. Here the
		 * DPMAIF clocks on and ARB0 |= 0xf0f before the modem starts. lapisdp_arbpre=0: k345.
		 */
		volatile uint32_t *ao = reg_map(0x10014000);
		uint32_t a0;

		if ((ifr[0xc8 / 4] >> 26) & 1) {
			ifr[0xc4 / 4] = 1u << 26;       /* ifrao_dpmaif_main on */
		}
		if ((ifr[0xe8 / 4] >> 17) & 1) {
			ifr[0xe4 / 4] = 1u << 17;       /* ifrao_dpmaif_26m on */
		}
		if ((ifr[0xac / 4] >> 3) & 1) {
			ifr[0xa8 / 4] = 1u << 3;        /* ifrao_cldmabclk (infra-dpmaif-blk-clk) on */
		}
		a0 = ao[0x1c / 4];
		ao[0x1c / 4] = a0 | 0xf0fu;
		__asm__ volatile ("dsb sy" ::: "memory");
		printf("LAPIS DPMAIF: k346: before the modem starts: ARB0 %#x -> %#x (CG3 %#x CG4 %#x CG2 %#x)\n", a0, ao[0x1c / 4],
		    ifr[0xc8 / 4], ifr[0xe8 / 4], ifr[0xac / 4]);
	}
	ccci_smc(LAPIS_MD_POWER_CONFIG, LAPIS_MD_KERNEL_BOOT_UP, &r);
	printf("LAPIS MODEM POWER: set MD boot slave: ret=%#llx boot_status_0=%#llx boot_status_1=%#llx boot_slave=%#llx\n",
	    r.a0, r.a1, r.a2, r.a3);
	int boot_wait = md_restarting ? 30 : (modem_quick ? 10 : 600);  /* k338: 3 s when restarting */

	for (int t = 0; t <= boot_wait; t++) {
		ccci_smc(LAPIS_MD_POWER_CONFIG, LAPIS_MD_BOOT_STATUS, &r);
		if ((uint32_t)r.a1 == 0x544300f1U) {
			modem_booted = 1;
		}
		{
			char w[48];

			snprintf(w, sizeof(w), "boot +%d00 ms (status %#x)", t, (uint32_t)r.a1);
			arb_watch(w, t == 0 || t == boot_wait);
		}
		if (md_restarting && modem_booted) {
			printf("LAPIS MODEM POWER: +%d00 ms: booted (restart)\n", t);
			break;
		}
		if (r.a0 != last.a0 || r.a1 != last.a1 || r.a2 != last.a2 || t == boot_wait) {
			printf("LAPIS MODEM POWER: +%d00 ms: boot_ret=%#llx status_0=%#llx status_1=%#llx%s\n", t, r.a0, r.a1, r.a2,
			    (uint32_t)r.a1 == 0x544300f1U ? " (booted)" : "");
			last = r;
		}
		delay_for_interval(100, NSEC_PER_MSEC);
	}
	if (modem_quick) {
		printf("LAPIS MODEM POWER: done (quick), booted=%d\n", modem_booted);
		return;
	}
	SAY_REGS("after 60 s");
	printf("LAPIS MODEM POWER: done\n");
#undef SAY_REGS
}

static void
modem_power_cycle_and_boot_quick(void)
{
	modem_quick = 1;
	modem_power_cycle_and_boot();
}

static void
ccif_dump_sram(volatile uint32_t *ccif, const char *when)
{
	printf("LAPIS CCIF: SRAM %s:\n", when);
	for (int i = 0; i < 128; i += 8) {
		printf("LAPIS CCIF: +%03x: %08x %08x %08x %08x %08x %08x %08x %08x\n", i * 4,
		    ccif[0x40 + i], ccif[0x41 + i], ccif[0x42 + i], ccif[0x43 + i],
		    ccif[0x44 + i], ccif[0x45 + i], ccif[0x46 + i], ccif[0x47 + i]);
	}
}

#define LAPIS_MD_INIT_CHK_ID 0x5555ffffU
#define LAPIS_AP_RT_WORDS 220
/* Android's AP runtime data, 2026-12-13 (device/captures/lapis_android_ccci_runtime_data_2026-12-13.txt) */
static const uint32_t lapis_ap_rt[LAPIS_AP_RT_WORDS] = {
	0x00000200, 0x00000010, 0x00000000, 0x000f0000, 0x00000002, 0x00000000, 0x00000201, 0x00000008,
	0x40010000, 0x00010000, 0x00000202, 0x00000008, 0x40043000, 0x000b4280, 0x00000103, 0x00000000,
	0x00000104, 0x00000000, 0x00000205, 0x00000010, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
	0x00000206, 0x00000010, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000207, 0x00000010,
	0x45d77042, 0x00000000, 0x00000000, 0x00000000, 0x00000208, 0x00000010, 0x00000000, 0x00000000,
	0x00000000, 0x00000000, 0x00000209, 0x00000010, 0x00000000, 0x00000079, 0x00000000, 0x00000000,
	0x0000020a, 0x00000010, 0x00000003, 0x00000000, 0x00000000, 0x00000000, 0x0000120b, 0x00000020,
	0x6b1e52d2, 0x00000000, 0xffffff88, 0x00000000, 0x00009ea4, 0x00000000, 0x0d432227, 0x00000000,
	0x0000020c, 0x00000010, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x0000020d, 0x00000008,
	0xd0000000, 0x03d1d9cc, 0x0000020e, 0x00000008, 0x40020000, 0x00008000, 0x0000020f, 0x00000010,
	0x40028000, 0x00001000, 0x48f00000, 0x0017c000, 0x00000210, 0x00000008, 0x49100000, 0x01400000,
	0x00000211, 0x00000008, 0x40029000, 0x00002000, 0x00000212, 0x00000008, 0x4002b000, 0x0000b000,
	0x00000213, 0x00000010, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000214, 0x00000004,
	0x00000df0, 0x00000115, 0x00000000, 0x00000116, 0x00000000, 0x00000117, 0x00000000, 0x00000118,
	0x00000000, 0x00000219, 0x00000008, 0x40116000, 0x00000000, 0x0000021a, 0x00000008, 0x40036000,
	0x0000d000, 0x0000021b, 0x00000000, 0x0000021c, 0x00000008, 0x400f7400, 0x0001e400, 0x0000011d,
	0x00000000, 0x0000021e, 0x00000008, 0x48000000, 0x00d80000, 0x0000021f, 0x00000008, 0x4a500000,
	0x00060000, 0x00000220, 0x00000004, 0x00000000, 0x00000121, 0x00000000, 0x00000122, 0x00000000,
	0x00000223, 0x00000008, 0x40000000, 0x00010000, 0x00000224, 0x00000008, 0x48d80000, 0x001727c0,
	0x00000125, 0x00000000, 0x00000226, 0x00000030, 0x00000000, 0x1e000000, 0xd0000000, 0x00000000,
	0x40000000, 0x00130000, 0x8c000000, 0x00000000, 0x48000000, 0x02560000, 0x88000000, 0x00000000,
	0x00000127, 0x00000000, 0x00000128, 0x00000000, 0x00000029, 0x00000000, 0x0000012a, 0x00000000,
	0x0000012b, 0x00000000, 0x0000012c, 0x00000000, 0x0000022d, 0x00000008, 0x40116000, 0x00010000,
	0x0000012e, 0x00000000, 0x0000012f, 0x00000000, 0x00000130, 0x00000000, 0x00000031, 0x00000000,
	0x00000032, 0x00000000, 0x00000033, 0x00000000, 0x00000034, 0x00000000, 0x00000035, 0x00000000,
	0x00000136, 0x00000000, 0x00000037, 0x00000000, 0x00000138, 0x00000000, 0x00000139, 0x00000000,
	0x0000003a, 0x00000000, 0x0000003b, 0x00000000, 0x0000003c, 0x00000000, 0x0000003d, 0x00000000,
	0x0000003e, 0x00000000, 0x0000003f, 0x00000000
};

extern void clock_get_calendar_microtime(clock_sec_t *secs, clock_usec_t *microsecs);

static volatile uint32_t *
ccif_clocks_and_map(void)
{
	volatile uint32_t *ifr = reg_map(0x10001000);
	const uint32_t cg = (1u << 12) | (1u << 13) | (1u << 23) | (1u << 26);
	uint32_t g = ifr[0x94 / 4];

	printf("LAPIS CCIF: clock gates CG1 sta %#x (ccif bits %#x set = off)\n", g, g & cg);
	if (g & cg) {
		ifr[0x8c / 4] = g & cg;
		printf("LAPIS CCIF: clocks on: CG1 sta %#x\n", ifr[0x94 / 4]);
	}
	return reg_map(0x10209000);
}

static int modem_read_exrec;
static int exrec_full;  /* k345: set for the dumps that say all 64 KB */
/*
 * k344: a stall that kicks do not clear (stall 3) makes the modem assert on purpose, as Android's md_cd_force_assert
 * (CCIF_INTERRUPT: channel AP_MD_SEQ_ERROR = 21), then Android's exception handshake (ccci_fsm_ee.c): on
 * D2H_EXCEPTION_INIT (16) H2D_EXCEPTION_ACK (16); INIT_DONE (17); on CLEARQ_DONE (18) 2 s then H2D_EXCEPTION_CLEARQ_ACK
 * (17); ALLQ_RESET (19). The exception area (0x8c010000) is said at INIT, INIT_DONE + 1 s, ALLQ_RESET and 15 s after
 * the assert: the modem's own record of what it was doing at the stall. Once per boot; data and calls are gone
 * after it until a reboot (no restart). lapisdp_assert=0: off.
 */
static int md_ee_assert = 0 /* k346: off by default (k344/k345: 1) */, md_ee_want, md_ee_state, md_ee_t0, md_ee_t;

static void
dump_exception_area(const char *when)
{
	volatile uint8_t *ex = (volatile uint8_t *)ml_io_map(0x8c010000, 0x10000);
	char run[97];
	int n = 0, shown = 0;

	printf("LAPIS EXREC: exception area 0x8c010000 %s\n", when);
	if (exrec_full) {
		/* k345: every non-zero 32-byte line of the 64 KB (k344 said only each page's first 64 bytes) */
		int lines = 0;

		for (uint32_t o = 0; o < 0x10000; o += 32) {
			volatile uint32_t *w = (volatile uint32_t *)(ex + o);

			if ((w[0] | w[1] | w[2] | w[3] | w[4] | w[5] | w[6] | w[7]) == 0) {
				continue;
			}
			lines++;
			printf("LAPIS EXFULL %s +%05x: %08x %08x %08x %08x %08x %08x %08x %08x\n", when, o, w[0], w[1], w[2], w[3],
			    w[4], w[5], w[6], w[7]);
		}
		printf("LAPIS EXFULL %s: %d non-zero lines\n", when, lines);
	}
	for (int pg = 0; pg < 16; pg++) {
		volatile uint32_t *w = (volatile uint32_t *)(ex + pg * 0x1000);
		int nz = 0;

		for (int i = 0; i < 16; i++) {
			nz |= w[i] != 0;
		}
		if (nz) {
			printf("LAPIS EXREC: +%05x: %08x %08x %08x %08x %08x %08x %08x %08x\n", pg * 0x1000, w[0], w[1], w[2], w[3], w[4],
			    w[5], w[6], w[7]);
			printf("LAPIS EXREC: +%05x: %08x %08x %08x %08x %08x %08x %08x %08x\n", pg * 0x1000 + 0x20, w[8], w[9], w[10],
			    w[11], w[12], w[13], w[14], w[15]);
		}
	}
	for (int i = 0; i <= 0x10000 && shown < 60; i++) {
		uint8_t c = i < 0x10000 ? ex[i] : 0;

		if (c >= 0x20 && c < 0x7f && n < 96) {
			run[n++] = (char)c;
			continue;
		}
		if (n >= 6) {
			int digits = 0;

			run[n] = 0;
			for (int k = 0; k < n; k++) {
				digits = (run[k] >= '0' && run[k] <= '9') ? digits + 1 : 0;
				if (digits >= 6) {     /* k344: runs of 6+ digits masked (was 10) */
					for (int m = k - 5; m <= k; m++) {
						run[m] = '#';
					}
				}
			}
			printf("LAPIS EXREC: str +%05x: %s\n", i - n, run);
			shown++;
		}
		n = 0;
	}
}

static int modem_serve, modem_band_gpio, modem_amms, modem_amms_copy, modem_fs_probe, modem_fs_serve, modem_fs_restore, modem_fs_cmpt;
static void serve_fs(uint32_t *m, int n);
static uint16_t rpc_seq, at_seq;      /* k337: at_seq out of send_at, both set back to 0 by a modem restart */

/* the normal rings, word access only (device memory) */
static volatile uint32_t *rings;

static uint32_t
rx_word(volatile uint32_t *buf, uint32_t len, uint32_t pos)
{
	return buf[(pos % len) / 4];
}

/* one packet from queue q's rx ring into out (words), returns ccci length or -1 */
static int
ring_take(int q, uint32_t *out, uint32_t max)
{
	volatile uint32_t *b = rings + ring_off(q_rx, q_tx, q) / 4 + 2, *buf = b + 6;
	uint32_t rd = b[0], wr = b[1], len = b[2], size, plen, total;

	if (len == 0 || rd >= len || wr >= len) {
		return -1;
	}
	size = (wr + len - rd) % len;
	if (size < 32 || rx_word(buf, len, rd) != 0xaabbaabbU) {
		if (size) {
			printf("LAPIS RX: q%d read %#x write %#x: no packet header (%08x)\n", q, rd, wr, rx_word(buf, len, rd));
		}
		return -1;
	}
	plen = rx_word(buf, len, rd + 4);
	total = (8 + plen + 8 + 7) & ~7u;
	if (total > size || rx_word(buf, len, rd + total - 8) != 0xccddeeffU) {
		printf("LAPIS RX: q%d len %#x of %#x: incomplete or bad footer\n", q, plen, size);
		return -1;
	}
	for (uint32_t i = 0; i < (plen + 3) / 4 && i < max; i++) {
		out[i] = rx_word(buf, len, rd + 8 + i * 4);
	}
	b[0] = (rd + total) % len;
	return (int)plen;
}

static int
ring_put(int q, const uint32_t *data, uint32_t dlen)
{
	volatile uint32_t *b = rings + ring_off(q_rx, q_tx, q) / 4 + 2, *buf = b + 6 + b[2] / 4;
	uint32_t rd = b[3], wr = b[4], len = b[5], total = (8 + dlen + 8 + 7) & ~7u, room;
	volatile uint32_t *ccif = reg_map(0x10209000);

	room = rd > wr ? rd - wr - 1 : len - wr + rd - 1;
	if (len == 0 || total >= room) {
		printf("LAPIS TX: q%d no room (read %#x write %#x len %#x)\n", q, rd, wr, len);
		return -1;
	}
	buf[wr % len / 4] = 0xaabbaabbU;
	buf[(wr + 4) % len / 4] = dlen;
	for (uint32_t i = 0; i < (dlen + 7) / 8 * 2; i++) {
		buf[(wr + 8 + i * 4) % len / 4] = i < (dlen + 3) / 4 ? data[i] : 0;
	}
	buf[(wr + total - 8) % len / 4] = 0xccddeeffU;
	buf[(wr + total - 4) % len / 4] = 0xccddeeffU;
	__asm__ volatile("dsb sy" ::: "memory");
	b[4] = (wr + total) % len;
	__asm__ volatile("dsb sy" ::: "memory");
	for (int i = 0; i < 100 && (ccif[1] & (1u << q)); i++) {
		delay(100);
	}
	ccif[1] = 1u << q;
	ccif[3] = (uint32_t)q;
	return 0;
}

/*
 * k266: k265's keypad call: AT+VTS answered OK, then the AT port said nothing more (the CLCC each second, both ATHs:
 * no echo) while speech messages kept coming; k264's AT+CHUP the same. Either the modem stopped reading our AT ring
 * (queue 5) or its answers wait in its ring to us with the notice lost. Each second: our ring to it (its read
 * pointer) and its ring to us (anything waiting) looked at; a stuck one is said and kicked (notified again / drained).
 */
static void serve_queues(volatile uint32_t *ccif, uint32_t rch);

/*
 * k268: mobile data, step 1 (read only). Android (k267 era capture): IPv4 internet on ccmni2, IPv6 on ccmni1, DPMAIF
 * rxq0 + txq0/1/3. Its RIL (vendor libmtk-ril.so) brings PDNs up with MediaTek's AT+EAPNACT (activate an APN,
 * an "aid"), AT+EPDN=<aid>,"addr" / "mtu" (the address), AT+EPDN=<aid>,"ifst",<n> (bind it to ccmniN),
 * AT+EGPCORDP (PCO), AT+EIPRL?. Here: queries only, and the DPMAIF registers read once (runtime FDT: ao_ul
 * 0x10014000 (+0x400 ao_dl, +0x800 ao_md_dl), pd_ul 0x1022d000 (+0x400 pd_misc), pd_md_misc 0x1022c000, pd_sram
 * 0x1022e000), only if both DPMAIF clock gates read open (a closed gate hangs the bus).
 */
static void
dpmaif_dump(const char *what, uint64_t pa, uint32_t bytes)
{
	volatile uint32_t *r = reg_map(pa);

	for (uint32_t o = 0; o < bytes; o += 32) {
		printf("LAPIS DPMAIF: %s +%03x: %08x %08x %08x %08x %08x %08x %08x %08x\n", what, o, r[o / 4], r[o / 4 + 1],
		    r[o / 4 + 2], r[o / 4 + 3], r[o / 4 + 4], r[o / 4 + 5], r[o / 4 + 6], r[o / 4 + 7]);
	}
}

static void
dpmaif_probe(void) __unused;
static void
dpmaif_probe(void)
{
	volatile uint32_t *ifr = reg_map(0x10001000);
	uint32_t cg3 = ifr[0xc8 / 4], cg4 = ifr[0xe8 / 4];

	printf("LAPIS DPMAIF: CG3 %#x (dpmaif_main %s), CG4 %#x (dpmaif_26m %s)\n", cg3, (cg3 >> 26) & 1 ? "GATED" : "on",
	    cg4, (cg4 >> 17) & 1 ? "GATED" : "on");
	if (((cg3 >> 26) & 1) || ((cg4 >> 17) & 1)) {
		printf("LAPIS DPMAIF: a gate is closed: registers not read\n");
		return;
	}
	dpmaif_dump("ao_ul", 0x10014000, 0x100);
	dpmaif_dump("ao_dl", 0x10014400, 0x100);
	dpmaif_dump("ao_md_dl", 0x10014800, 0x80);
	dpmaif_dump("pd_ul", 0x1022d000, 0x100);
	dpmaif_dump("pd_misc", 0x1022d400, 0x100);
	dpmaif_dump("pd_md_misc", 0x1022c000, 0x40);
	dpmaif_dump("pd_sram", 0x1022e000, 0x100);
	printf("LAPIS DPMAIF: registers read\n");
}

/*
 * k269: activate the internet PDN the way the vendor RIL (libmtk-ril.so RmcDcCommonReqHandler::activatePdn) does:
 * the APN into the modem's APN table (AT+EAPNSET="<apn>",1,"<user>","<pwd>" answers +EAPNSET: <cmdIndex>; op 2 sets
 * type/protocol), then AT+EAPNACT=1,"<apn>","<profile type>",<cmdIndex> (answers "+CGEV: ME PDN ACT <aid>"), then
 * AT+EPDN=<aid>,"addr" / "mtu". k268: the network's default bearer is up (CGCONTRDP cid 0, DNS, MTU 1500) but no
 * PDN is the AP's yet (EPDN 0-2 "addr": CME 0). No "ifst" (the interface binding) yet: DPMAIF is not set up.
 * The APN comes from AT+CGDCONT? (cid 0).
 */
static char data_apn[64];
static int data_aid = -1;
static unsigned data_q;
static int data_q_end_t;
static int data_retry_t, data_off;   /* k296 */
static unsigned data_retries;
/*
 * k270: k269's EAPNSET op 1 / op 2 answered OK (no +EAPNSET: line), AT+EAPNSET? CME 100, and
 * AT+EAPNACT=1,"<apn>","default",0 answered +CME ERROR: 5873 (0x16f1, a cause the RIL's convertFailCauseToRilStandard
 * passes through). The RIL's EAPNSET ops are per-item numbers (op, op + 1), so the cmdIndex is likely 1-based: try
 * 1 and 2, and the query forms.

 * k271: k270: index 1 / 2 / "default,supl" all +CME ERROR: 5841 (index 0 was 5873, so 1 matched the table), and
 * AT+CGPADDR=0 gives the default bearer's IPv4 address. The RIL also tells the modem data is on before any
 * activation: "Single SIM project, send EDALLOW=1 at boot time" and requestSyncDataSettingsToMd's
 * AT+ECNCFG=<dataOn>,<dataRoaming>,,<imsTestMode>. Neither was sent so far.
 */
/*
 * k272: Android's RIL does not bring data up with AT at all (data_cap3/4): it sends MIPC messages on ttyCMIPC
 * (CCCI MIPC0 TX 215 / RX 214, AT queue 5): DATA_SET_DATA_ALLOW_REQ 0x020d (no TLVs), then DATA_ACT_CALL_REQ 0x0201
 * -> DATA_ACT_CALL_CNF 0x0202 (TLV 0x0000 = result, 0 = ok), and the modem's INTERNAL_EIF_IND 0x4302 (the
 * interface). The request's TLVs as Android sent them (user/password 0x8106/0x8107 left out: no auth type sent).
 */
static const char *const data_tmpl[] = {
	"AT+CGDCONT?\r", "@config", "@apnlist", "@allow", "@act", "@act_auth", "@wait", "@wait", "@wait", "AT+CGPADDR=0\r", "AT+CGCONTRDP\r",
};
#define DATA_STEPS (sizeof(data_tmpl) / sizeof(data_tmpl[0]))

static int
data_cmd(unsigned q, char *cmd, size_t n)
{
	const char *t = data_tmpl[q];

	if (t[0] == '@' && strcmp(t, "@addr") != 0 && strcmp(t, "@mtu") != 0) {
		if (data_apn[0] == 0) {
			printf("LAPIS DATA: no APN from CGDCONT: stopping\n");
			return -1;
		}
		return strcmp(t, "@allow") == 0 ? 2 : strcmp(t, "@act") == 0 ? 3 : strcmp(t, "@act_auth") == 0 ? 4 :
		       strcmp(t, "@config") == 0 ? 5 : strcmp(t, "@apnlist") == 0 ? 6 : 0;
	}
	if (strcmp(t, "@addr") == 0 || strcmp(t, "@mtu") == 0) {
		printf("LAPIS DATA: PDN aid %d\n", data_aid);
		if (data_aid < 0) {
			return 0;
		}
		snprintf(cmd, n, "AT+EPDN=%d,\"%s\"\r", data_aid, t + 1);
		return 1;
	}
	if (strchr(t, '%') != NULL) {
		if (data_apn[0] == 0) {
			printf("LAPIS DATA: no APN from CGDCONT: stopping\n");
			return -1;
		}
		if (strncmp(t, "AT+EAPNACT=1", 12) == 0 && data_aid >= 0) {
			return 0;       /* one PDN is enough */
		}
		snprintf(cmd, n, t, data_apn);
		return 1;
	}
	strlcpy(cmd, t, n);
	return 1;
}

static int
first_int(const char *p)
{
	while (*p == ' ') {
		p++;
	}
	if (*p < '0' || *p > '9') {
		return -1;
	}
	int v = 0;

	while (*p >= '0' && *p <= '9') {
		v = v * 10 + (*p++ - '0');
	}
	return v;
}

static void
ring_watch(int q)
{
	static uint32_t last_rd = ~0u, stuck_s;
	volatile uint32_t *b = rings + ring_off(q_rx, q_tx, q) / 4 + 2;
	uint32_t trd = b[3], twr = b[4], rrd = b[0], rwr = b[1];
	volatile uint32_t *ccif = reg_map(0x10209000);

	if (rrd != rwr) {
		printf("LAPIS RING: q%d: the modem's ring to us has %u bytes waiting with no notice: read now\n", q,
		    (rwr + b[2] - rrd) % (b[2] ? b[2] : 1));
		serve_queues(ccif, 1u << q);
	}
	if (trd != twr && trd == last_rd) {
		stuck_s++;
		printf("LAPIS RING: q%d: the modem has not read our ring for %u s (read %#x write %#x, busy %#x): notified again\n",
		    q, stuck_s, trd, twr, ccif[1]);
		ccif[1] = 1u << q;
		ccif[3] = (uint32_t)q;
	} else {
		if (stuck_s) {
			printf("LAPIS RING: q%d: the modem reads our ring again\n", q);
		}
		stuck_s = 0;
	}
	last_rd = trd;
}

static void
say_bytes(const char *what, const uint32_t *w, uint32_t n)
{
	char t[49];
	int k = 0, digits = 0;

	for (uint32_t i = 0; i < n && k < 48; i++) {
		char c = (char)((w[i / 4] >> ((i % 4) * 8)) & 0xff);

		if (c >= 0x20 && c < 0x7f) {
			digits = (c >= '0' && c <= '9') ? digits + 1 : 0;
			t[k++] = digits >= 6 ? '#' : c;
		} else if (k && t[k - 1] != ' ') {
			t[k++] = ' ';
			digits = 0;
		}
	}
	t[k] = 0;
	printf("LAPIS RX:   %s \"%s\"\n", what, t);
}

/* SIM hot-plug attributes, Android's DT (types: num, debounce, pola, sens, socket, dedicated, src-pin) */
static const int32_t sim1_eint[7] = { 0, 10, 0, 0, 0, 0, 1 };

static uint32_t dp_map_if = 0xff, dp_map_q = 0xff;   /* k284: the modem's LHIF mapping */

static void
serve_rpc(uint32_t *m, int mlen)
{
	uint32_t op = m[4], np = m[5], *p = &m[6], rep[64], *o = &rep[6];
	uint32_t plen[6] = { 0 }, *pbuf[6] = { 0 }, out_n = 0;
	int32_t ret = 0;

	for (uint32_t i = 0; i < np && i < 6; i++) {
		plen[i] = *p;
		pbuf[i] = p + 1;
		p += 1 + (plen[i] + 3) / 4;
	}
	printf("LAPIS RPC: op %#x, %u params (lens %u %u %u %u), buffer %u\n", op, np, plen[0], plen[1], plen[2], plen[3], m[3]);
#define OUT(len_, src_, n_) do { *o++ = (len_); for (uint32_t z = 0; z < (n_); z++) *o++ = (src_)[z]; out_n++; } while (0)
	if (op == 0x4009 && np == 1 && (plen[0] == 425 || plen[0] == 271)) {
		int v2 = plen[0] == 425, pins = v2 ? 10 : 6;
		uint32_t req = v2 ? (pbuf[0][0] & 0xffff) : (pbuf[0][0] & 0xff), valid = v2 ? pbuf[0][0] >> 16 : (pbuf[0][0] >> 8) & 0xff;
		uint32_t outw[22];

		printf("LAPIS RPC: GET_GPIO_ADC v%d reqMask %#x validPins %#x\n", v2 ? 2 : 1, req, valid);
		for (int i = 0; i < pins; i++) {
			if (valid & (1u << i)) {
				uint32_t nm[9] = { 0 };
				const uint8_t *src = (const uint8_t *)pbuf[0] + (v2 ? 4 : 2) + i * 34;

				for (int k = 0; k < 34 && k < 35; k++) {
					((uint8_t *)nm)[k] = src[k];
				}
				((uint8_t *)nm)[34] = 0;
				printf("LAPIS RPC:   gpio %d name \"%s\"\n", i, (char *)nm);
			}
		}
		for (int i = 0; i < 22; i++) {
			outw[i] = 0x0f0f0f0fU;
		}
		for (int i = 0; modem_band_gpio && v2 && i < pins; i++) {
			static const uint8_t band_val[4] = { 0, 0, 1, 0 };
			const char *src = (const char *)pbuf[0] + 4 + i * 34;
			const char *pre = "GPIO_FDD_Band_Support_Detection_";
			int k = 0, d;

			if (!(valid & (1u << i))) {
				continue;
			}
			while (pre[k] && src[k] == pre[k]) {
				k++;
			}
			d = src[k] - '1';
			if (pre[k] == 0 && d >= 0 && d < 4 && src[k + 1] == 0) {
				outw[i] = 190 + d;                 /* gpioPinNum[i] (md view) */
				outw[10 + i] = band_val[d];        /* gpioPinValue[i] */
				printf("LAPIS RPC:   gpio %d -> GPIO%d value %d (Android)\n", i, 190 + d, band_val[d]);
			}
		}
		OUT(4, (uint32_t *)&ret, 1);
		OUT(v2 ? 88 : 56, outw, v2 ? 22 : 14);
	} else if (op == 0x400d && np == 1 && plen[0] >= 8) {
		/*
		 * k284: IPC_RPC_CCCI_LHIF_MAPPING {net_if (ccmni index), lhif_q}, sent at the data call. Android's
		 * ccci_rpc_remap_queue moves that ccmni's TX to txq 0 (LHIF_HWQ_AP_UL_Q0) or txq 3 (Q1, IMS) and answers
		 * two words of 0 (OK). Through k283 we answered FS_NO_OP.
		 */
		uint32_t z = 0;

		dp_map_if = pbuf[0][0];
		dp_map_q = pbuf[0][1];
		printf("LAPIS RPC: LHIF_MAPPING ccmni%u -> lhif queue %u: OK\n", dp_map_if, dp_map_q);
		OUT(4, &z, 1);
		OUT(4, &z, 1);
	} else if (op == 0x4005 && np >= 3 && plen[0] >= 1) {
		char nm[40] = { 0 };
		uint32_t type = pbuf[2][0];
		int sim1;

		for (uint32_t k = 0; k < plen[0] && k < 39; k++) {
			nm[k] = ((char *)pbuf[0])[k];
		}
		sim1 = !strncmp(nm, "MD1_SIM1_HOT_PLUG_EINT", plen[0]) || !strncmp(nm, "MD1-SIM1-HOT-PLUG-EINT", plen[0]);
		if (sim1 && type < 7) {
			int32_t v = sim1_eint[type];

			OUT(4, (uint32_t *)&ret, 1);
			OUT(4, (uint32_t *)&v, 1);
			printf("LAPIS RPC: GET_EINT_ATTR %s type %u -> %d\n", nm, type, v);
		} else {
			ret = type < 7 ? -11 : -12;
			OUT(4, (uint32_t *)&ret, 1);
			OUT(4, (uint32_t *)&ret, 1);
			printf("LAPIS RPC: GET_EINT_ATTR %s type %u -> error %d\n", nm, type, ret);
		}
	} else if (op == 0x4002 && modem_gpionum && np >= 1 && plen[0] >= 1) {
		static const struct {
			const char *name;
			int32_t pin;
		} pins[] = {
			{ "GPIO_SIM1_HOT_PLUG", 46 }, { "GPIO_SIM1_SCLK", 83 }, { "GPIO_SIM1_SRST", 84 }, { "GPIO_SIM1_SIO", 85 },
			{ "GPIO_SIM2_HOT_PLUG", 47 }, { "GPIO_SIM2_SCLK", 86 }, { "GPIO_SIM2_SRST", 87 }, { "GPIO_SIM2_SIO", 88 },
			{ "GPIO_FDD_BAND_SUPPORT_DETECT_1ST_PIN", 190 }, { "GPIO_FDD_BAND_SUPPORT_DETECT_2ND_PIN", 191 },
			{ "GPIO_FDD_BAND_SUPPORT_DETECT_3RD_PIN", 192 }, { "GPIO_FDD_BAND_SUPPORT_DETECT_4TH_PIN", 193 },
		};
		char nm[48] = { 0 };
		int32_t pin = -5;

		for (uint32_t k = 0; k < plen[0] && k < 47; k++) {
			char c = ((char *)pbuf[0])[k];

			nm[k] = c == '-' ? '_' : c;
		}
		for (uint32_t k = 0; k < sizeof(pins) / sizeof(pins[0]); k++) {
			size_t l = strlen(pins[k].name);

			if (strncmp(nm, pins[k].name, l) == 0 && (nm[l] == 0 || nm[l] == ' ')) {
				pin = pins[k].pin;
			}
		}
		ret = 0;
		OUT(4, (uint32_t *)&ret, 1);
		OUT(4, (uint32_t *)&pin, 1);
		printf("LAPIS RPC: GET_GPIO_NUM %s -> %d\n", nm, pin);
	} else if (op == 0x4014 && modem_amms && np == 1 && plen[0] == 188) {
		const uint8_t *rq = (const uint8_t *)pbuf[0];
		uint32_t outr[2] = { 0, 0 };
		static uint32_t amms_n;

		for (int i = 0; i < 47; i += 8) {
			printf("LAPIS AMMS: req +%03x: %08x %08x %08x %08x %08x %08x %08x %08x\n", i * 4, pbuf[0][i], pbuf[0][i + 1],
			    pbuf[0][i + 2], pbuf[0][i + 3], pbuf[0][i + 4], pbuf[0][i + 5], pbuf[0][i + 6], i + 7 < 47 ? pbuf[0][i + 7] : 0);
		}
		((uint8_t *)outr)[1] = rq[1];
		if (rq[0] == 1) {
			int bad = rq[4] != 3 || rq[5] > 15;

			amms_n = rq[5];
			for (uint32_t i = 0; !bad && i < amms_n; i++) {
				uint32_t st = pbuf[0][2 + i * 2], sz = pbuf[0][3 + i * 2];

				printf("LAPIS AMMS: INIT set %u start %#x size %#x\n", i, st, sz);
				bad = st + sz > 0x819460;
			}
			((uint8_t *)outr)[0] = bad ? 0xfe : 0;
			((uint8_t *)outr)[4] = 3;
			ret = bad ? -1 : 0;
			printf("LAPIS AMMS: INIT seq %u ver %u sets %u -> %s\n", rq[1], rq[4], rq[5], bad ? "bad" : "ok");
		} else if (rq[0] == 2) {
			for (uint32_t i = 0; i < amms_n && i < 15; i++) {
				printf("LAPIS AMMS: COPY set %u src %#x dst %#x len %#x\n", i, pbuf[0][2 + i * 3], pbuf[0][3 + i * 3],
				    pbuf[0][4 + i * 3]);
			}
			if (modem_amms_copy) {
				int bad = 0;
				uint8_t *buf = kalloc_data(0x10000, Z_WAITOK);
				static volatile uint32_t *drdi;

				if (drdi == NULL) {
					drdi = (volatile uint32_t *)ml_io_map(0x8c116000, 0x10000);
				}
				static int hdr_ok;

				if (!hdr_ok && buf != NULL) {
					uint32_t *h = (uint32_t *)buf;
					int e = ufshc_read(2, 0x2a800000ULL + 0x3505900ULL, buf, 512);

					hdr_ok = e == 0 && h[0] == 0x58881688 && h[1] == 0x819460 && memcmp(buf + 8, "md1drdi", 8) == 0 ? 1 : -1;
					printf("LAPIS AMMS: md1drdi header on UFS: err %d, %08x %08x '%.8s' -> %s\n", e, h[0], h[1],
					    (char *)buf + 8, hdr_ok == 1 ? "ok" : "WRONG, no copy");
				}
				bad = hdr_ok != 1;
				for (uint32_t i = 0; !bad && i < amms_n && i < 15; i++) {
					uint32_t src = pbuf[0][2 + i * 3], dst = pbuf[0][3 + i * 3], len = pbuf[0][4 + i * 3];
					int e;

					if (len == 0) {
						continue;
					}
					if (buf == NULL || len > 0x10000 || dst + len > 0x10000 || src + len > 0x819460 || (dst & 3)) {
						printf("LAPIS AMMS: COPY set %u refused (src %#x dst %#x len %#x)\n", i, src, dst, len);
						bad = 1;
						break;
					}
					e = ufshc_read(2, 0x2a800000ULL + 0x3505b00ULL + src, buf, len);
					if (e != 0) {
						printf("LAPIS AMMS: COPY set %u: UFS read error %d\n", i, e);
						bad = 1;
						break;
					}
					for (uint32_t w = 0; w < (len + 3) / 4; w++) {
						uint32_t v;

						memcpy(&v, buf + w * 4, 4);
						drdi[dst / 4 + w] = v;
					}
					__asm__ volatile ("dsb sy" ::: "memory");
					printf("LAPIS AMMS: COPY set %u: %#x bytes from md1drdi+%#x to DRDI+%#x, first %08x %08x %08x %08x\n",
					    i, len, src, dst, drdi[dst / 4], drdi[dst / 4 + 1], drdi[dst / 4 + 2], drdi[dst / 4 + 3]);
				}
				if (buf != NULL) {
					kfree_data(buf, 0x10000);
				}
				((uint8_t *)outr)[0] = bad ? 0xff : 0;
				((uint8_t *)outr)[4] = rq[4] == 1 ? 0 : 0xff;
				ret = bad ? -1 : 0;
				printf("LAPIS AMMS: COPY seq %u last %u: %s\n", rq[1], rq[4], bad ? "failed" : "done");
			} else {
				((uint8_t *)outr)[0] = 0xff;
				ret = -1;
				printf("LAPIS AMMS: COPY seq %u last %u: answered copy fail (no md1drdi bytes on iOS yet)\n", rq[1], rq[4]);
			}
		} else {
			((uint8_t *)outr)[0] = 0xff;
			ret = -1;
			printf("LAPIS AMMS: unknown cmd %u\n", rq[0]);
		}
		OUT(4, (uint32_t *)&ret, 1);
		OUT(8, outr, 2);
	} else {
		ret = -1;
		OUT(4, (uint32_t *)&ret, 1);
		for (uint32_t i = 0; i < np && i < 4; i++) {
			say_bytes("param", pbuf[i], plen[i] < 64 ? plen[i] : 64);
		}
		printf("LAPIS RPC: op %#x not handled: FS_NO_OP\n", op);
	}
#undef OUT
	rep[0] = m[0];
	rep[1] = (uint32_t)((o - rep) * 4);
	rep[2] = 33u | ((uint32_t)(rpc_seq++ & 0x7fff) << 16) | (1u << 31);
	rep[3] = m[3];
	rep[4] = op | 0xffff0000U;
	rep[5] = out_n;
	(void)mlen;
	printf("LAPIS RPC: reply %u bytes, %u params: %s\n", rep[1], out_n, ring_put(1, rep, rep[1]) == 0 ? "sent" : "NOT sent");
}


static int at_ring_seen;        /* k243: an incoming call said RING */
static int at_clcc_ring;        /* k244: CLCC state 4 counts as RING */
static int at_clcc_pending, at_clcc_lines, at_no_call, at_no_carrier;  /* k253: is a call still there? */
static char at_last_clcc[160];
static int at_quiet_send;      /* k257: the next send_at is not said (a number) */
static int at_loud;            /* k265: every AT line said (the hang-up) */
/*
 * k361: VoLTE. Android (ims_cap, read-only) turns IMS on with AT+EIAREG=1 and IMS_SET_CONFIG (= AT+EIMSCFG=
 * <volte>,<vilte>,<wfc>,<viwifi>,<sms>,<eims>), then hands the modem its APN list; the modem opens the ims PDN by
 * itself and registers (+EIREG=1 / +CIREGU:1) ~11 s later. Here, once registered and the data steps are done: CIREG=2
 * (+CIREGU reports), EIAREG=1, EIMSCFG=1,1,0,0,1,1 (VoLTE + SMS + emergency; no Wi-Fi Calling yet), then the state
 * asked at +15 s and +45 s. lapisims=0: none of it (k360).
 */
static int ims_on = 1;
static unsigned ims_q;
static int ims_t;
static int ims_reg = -1;        /* +CIREGU / +CIREG <reg>: -1 not said */
/*
 * k378 (k377 did not build): k376 RESULT: lapiscall_ul_db=18 took the far side's echo away (voice still fine). Data ran in call 1 and after
 * it (up to 2 MB/s), then in call 2 the modem dropped the internet PDN by itself (+EIF: 101, ifdown; the call ended
 * 2 s later) and nothing brought it back: no data until reboot. Now an ifdown of the internet PDN's interface
 * (DATA_ACT_CALL_CNF 0x012a, 101 here) runs the data steps again (as k314's cycle, without its DEACT), also in a
 * VoLTE call. At most 30 times a boot.
 */
static int inet_eif = -1;               /* the internet PDN's +EIF id (CNF 0x012a) */
static volatile int inet_lost;          /* its ifdown seen; the main loop brings it back */
static unsigned inet_back_n;
/*
 * k362: k361 RESULT: every command OK, but no ims PDN and +CIREG: 2,0,0 (EIMSCFG? answers only OK). Android hands the
 * modem its APN list (APN_ADD_PROFILE_LIST, ims APN in it) 0.4 s before the modem opens the ims PDN. We have the ims
 * DATA_ACT_CALL_REQ's layout (data_cap4: 0x010f 0, 0x0102 2, 0x010a 3, 0x010d with "ims"): ask for the ims PDN
 * ourselves after EIMSCFG. Its CNF is kept apart from the internet call's (ims_act_tx): en1 is not touched.
 */
static uint32_t ims_act_tx = 0x10000;
static int ims_pre_done;        /* k364 */
/*
 * k364: k363 RESULT: EAPNLOCK / both EAPNSET / EAPNLOCK=0 all OK, EIREG=1 CME 100, still +CIREG: 2,0,0 and no ims PDN.
 * All of it went in after the radio had attached; on Android after an airplane toggle the modem registers IMS 8 s
 * after radio on with no new APN list: it sets the ims PDN up at attach. Now the IMS config and the ims APN go in
 * before AT+EFUN=1 (tt 34.5-37.6 s); after registration only the CIREG? checks are left.
 */
/*
 * k363: k362 RESULT: the ims PDN came up (CNF 0, IPv6 link-local, +EIF: 202) but the modem's IMS stack never registered
 * on it (+CIREG: 2,0,0; it went down with the call's fallback). Android's boot log (adb, read-only): APN_ADD_PROFILE_LIST
 * at 05.391, the modem's own ims PDN at 05.812, registered at 06.45: the stack opens its PDN itself once the ims APN
 * is in its table. The list's contents are hidden in the log (secret TLV), but the AT version of the same RIL
 * (libmtk-ril.so RmcDcCommonReqHandler::requestSyncApnTable) does it in text: AT+EAPNLOCK=1, AT+EAPNSET="ims",1,"",""
 * (user/password), AT+EAPNSET="ims",2,"type=ims;protocol=IPV4V6;..." (its parameters), AT+EAPNLOCK=0. Now that, after
 * EIMSCFG, and no PDN forced (lapisims=2: k362's MIPC ims call as well).
 */
static int at_vtd_set;         /* k265: AT+VTD=2 sent (tones of 0.2 s) */
/*
 * k267: one AT command at a time in normal mode. k266: a single AT+VTS sometimes answered OK at once (call 2), sometimes
 * not for seconds (call 3; it ended with the hang-up), and three tones with the CLCC each second sent meanwhile left
 * the port silent for good (call 4: no ATH echo). V.250: a character received while a command runs aborts it; the
 * modem's DTMF in progress does not survive that. So a command waits for the last one's final result (OK, ERROR,
 * +CME ERROR, NO CARRIER, BUSY, NO ANSWER, CONNECT), at most 8 s; only the hang-up's ATH does not wait.
 */
static int at_busy, at_busy_t, at_t;

/*
 * k290: bars from LTE/NR RSRP (AT+CESQ: dBm = value - 141 for LTE, value - 157 for NR) when known, else from CSQ;
 * called after each +CSQ (the last of the three answers in a round). Said when anything changes; the operator's name
 * only by its length (no network names in the log).
 */
static void
net_update(void)
{
	static int said_bars = -2, said_type = -2, said_len = -1;
	int bars, dbm = 0, type, len;

	if (net_oper[0] == 0) {
		bars = 0;
	} else if (net_rsrp >= 0 && net_rsrp <= 97) {
		dbm = net_rsrp - 141;
		bars = dbm >= -95 ? 4 : dbm >= -105 ? 3 : dbm >= -115 ? 2 : dbm >= -125 ? 1 : 0;
	} else if (net_nr_rsrp >= 0 && net_nr_rsrp <= 126) {
		dbm = net_nr_rsrp - 157;
		bars = dbm >= -90 ? 4 : dbm >= -100 ? 3 : dbm >= -110 ? 2 : dbm >= -120 ? 1 : 0;
	} else if (net_csq >= 0 && net_csq <= 31) {
		dbm = -113 + 2 * net_csq;
		bars = net_csq >= 20 ? 4 : net_csq >= 14 ? 3 : net_csq >= 8 ? 2 : net_csq >= 3 ? 1 : 0;
	} else {
		bars = 0;
	}
	if (bars == 0 && net_oper[0] != 0) {
		bars = 1;       /* registered: at least one bar, as iOS shows */
	}
	net_bars = bars;
	type = net_type(net_act);
	len = (int)strlen(net_oper);
	if (bars != said_bars || type != said_type || len != said_len) {
		printf("LAPIS NET: %d bars (%d dBm; CSQ %d, RSRP %d, NR RSRP %d), AcT %d -> type %d, operator name %d chars\n",
		    bars, dbm, net_csq, net_rsrp, net_nr_rsrp, net_act, type, len);
		said_bars = bars; said_type = type; said_len = len;
	}
}

/* k236: the AT port's text, line by line, long digit runs masked */
static void
say_at_text(const uint8_t *t, uint32_t n)
{
	char line[160], raw[160];
	uint32_t k = 0, digits = 0;

	for (uint32_t i = 0; i <= n; i++) {
		uint8_t c = i < n ? t[i] : '\n';

		if (k < sizeof(raw) - 1) {
			raw[k] = (char)c;       /* k258: unmasked, for the caller's number only (never printed) */
		}

		if (c == '\r' || c == '\n' || k >= sizeof(line) - 2) {
			if (k > 0) {
				int is_clcc = strncmp(line, "+CLCC: ", 7) == 0;

				line[k] = 0;
				/* k253: a normal call: the call's own state, no idle polling chatter */
				if (strcmp(line, "AT+CLCC") == 0) {
					at_clcc_pending = 1;
					at_clcc_lines = 0;
				} else if (is_clcc) {
					at_clcc_lines++;
					/* +CLCC: <id>,<dir>,<stat>,... */
					const char *c1 = strchr(line + 7, ','), *c2 = c1 ? strchr(c1 + 1, ',') : NULL;

					if (c2 != NULL && c2[1] >= '0' && c2[1] <= '9') {
						cell_state = c2[1] - '0';
					}
					/* k258: the number, field 6 ("..."), from the unmasked copy */
					raw[k] = 0;
					const char *q1 = strchr(raw, '"'), *q2 = q1 ? strchr(q1 + 1, '"') : NULL;

					if (q1 != NULL && q2 != NULL && (size_t)(q2 - q1 - 1) < sizeof(cell_number)) {
						memcpy(cell_number, q1 + 1, (size_t)(q2 - q1 - 1));
						cell_number[q2 - q1 - 1] = 0;
					}
				} else if (strcmp(line, "OK") == 0 && at_clcc_pending) {
					at_clcc_pending = 0;
					at_no_call = at_clcc_lines == 0;
					if (at_no_call) {
						cell_state = -1;
					}
				} else if (strncmp(line, "NO CARRIER", 10) == 0 || strcmp(line, "BUSY") == 0 ||
				    strcmp(line, "NO ANSWER") == 0) {
					at_no_carrier = 1;
				}
				if (strcmp(line, "OK") == 0 || strcmp(line, "ERROR") == 0 || strncmp(line, "+CME ERROR", 10) == 0 ||
				    strncmp(line, "+CMS ERROR", 10) == 0 || strncmp(line, "NO CARRIER", 10) == 0 ||
				    strcmp(line, "BUSY") == 0 || strcmp(line, "NO ANSWER") == 0 || strncmp(line, "CONNECT", 7) == 0) {
					at_busy = 0;   /* k267: a final result */
				}
				/* k290: the status bar's signal, network type and operator */
				int is_net = strncmp(line, "+CSQ: ", 6) == 0 || strncmp(line, "+CESQ: ", 7) == 0 ||
				    strncmp(line, "+COPS: ", 7) == 0 || strncmp(line, "AT+CSQ", 6) == 0 ||
				    strncmp(line, "AT+CESQ", 7) == 0 || strncmp(line, "AT+COPS", 7) == 0;

				if (strncmp(line, "+CSQ: ", 6) == 0) {
					net_csq = first_int(line + 6);
					net_update();
				} else if (strncmp(line, "+CESQ: ", 7) == 0) {
					/* <rxlev>,<ber>,<rscp>,<ecno>,<rsrq>,<rsrp>[,<ss_rsrq>,<ss_rsrp>,<ss_sinr>] */
					const char *f = line + 7;
					int i;

					for (i = 0; i < 5 && f != NULL; i++) {
						f = strchr(f, ',');
						f = f ? f + 1 : NULL;
					}
					net_rsrp = f ? first_int(f) : 255;
					for (i = 0; i < 2 && f != NULL; i++) {
						f = strchr(f, ',');
						f = f ? f + 1 : NULL;
					}
					net_nr_rsrp = f ? first_int(f) : 255;
				} else if (strncmp(line, "+COPS: ", 7) == 0) {
					/* +COPS: <mode>[,<format>,"<oper>"[,<AcT>]] (from the unmasked copy) */
					raw[k] = 0;
					const char *q1 = strchr(raw, '"'), *q2 = q1 ? strchr(q1 + 1, '"') : NULL;

					if (q1 != NULL && q2 != NULL && (size_t)(q2 - q1 - 1) < sizeof(net_oper)) {
						memcpy(net_oper, q1 + 1, (size_t)(q2 - q1 - 1));
						net_oper[q2 - q1 - 1] = 0;
						net_act = q2[1] == ',' ? first_int(q2 + 2) : 7;
					} else {
						net_oper[0] = 0;        /* not registered */
						net_act = -1;
					}
				}
				if (strncmp(line, "+CGDCONT: 0,", 12) == 0) {
					/* k269: +CGDCONT: 0,"<type>","<apn>",... (from the unmasked copy) */
					raw[k] = 0;
					const char *a1 = strchr(raw, '"'), *a2 = a1 ? strchr(a1 + 1, '"') : NULL;
					const char *a3 = a2 ? strchr(a2 + 1, '"') : NULL, *a4 = a3 ? strchr(a3 + 1, '"') : NULL;

					if (a4 != NULL && (size_t)(a4 - a3 - 1) < sizeof(data_apn)) {
						memcpy(data_apn, a3 + 1, (size_t)(a4 - a3 - 1));
						data_apn[a4 - a3 - 1] = 0;
					}
				} else if (strcmp(line, "+EIND: 128") == 0 && modem_eind == 0) {
					modem_eind = 1;
				} else if (strncmp(line, "+CGEV: ME PDN ACT ", 18) == 0) {
					/* k361: the modem's own ims PDN also says this: only the first (ours) */
					if (data_aid < 0) {
						data_aid = first_int(line + 18);
					} else {
						printf("LAPIS IMS: k361: another PDN up (aid %d): the ims one?\n", first_int(line + 18));
					}
				} else if (strncmp(line, "+EIF: ", 6) == 0 && strnstr(line, "ifdown", 80) != NULL && inet_eif >= 0 &&
				    first_int(line + 6) == inet_eif) {
					inet_lost = 1;          /* k377 */
					printf("LAPIS DATA: k377: the modem dropped the internet PDN (+EIF %d ifdown): bringing it back\n",
					    inet_eif);
				} else if (strncmp(line, "+CIREGU: ", 9) == 0 || strncmp(line, "+CIREG: ", 8) == 0) {
					const char *v = line + (line[6] == 'U' ? 9 : 8);
					int r;

					if (line[6] != 'U') {   /* +CIREG: <n>,<reg>[,<ext>] */
						v = strchr(v, ',');
						v = v ? v + 1 : "0";
					}
					r = first_int(v);
					if (r != ims_reg) {
						ims_reg = r;
						printf("LAPIS IMS: k361: VoLTE (IMS) %s\n", r == 1 ? "REGISTERED" : "not registered");
					}
				} else if (strncmp(line, "+EAPNACT: ", 10) == 0 && data_aid < 0) {
					data_aid = first_int(line + 10);
				}
				if (strncmp(line, "ATD", 3) == 0) {
					printf("LAPIS AT <: ATD (number not said)\n");
				} else if (is_net && modem_quiet && !at_loud) {
					/* k290: polled every 10 s: said by net_update() when the bars, type or operator change */
				} else if (!modem_quiet || at_loud || (!is_clcc && strcmp(line, "AT+CLCC") != 0 && strcmp(line, "OK") != 0) ||
				    (is_clcc && strcmp(line, at_last_clcc) != 0)) {
					printf("LAPIS AT <: %s\n", line);
				}
				if (is_clcc) {
					strlcpy(at_last_clcc, line, sizeof(at_last_clcc));
				}
				if (strncmp(line, "RING", 4) == 0 || strncmp(line, "+CRING", 6) == 0) {
					at_ring_seen = 1;
				}
				if (at_clcc_ring && strncmp(line, "+CLCC: ", 7) == 0 && line[7] >= '1' && line[7] <= '9' &&
				    strncmp(line + 8, ",1,4,", 5) == 0) {
					at_ring_seen = 1;       /* k244: an incoming call, ringing */
				}
			}
			k = 0;
			digits = 0;
			continue;
		}
		if (c < 0x20 || c > 0x7e) {
			c = '.';
		}
		if (c >= '0' && c <= '9') {
			if (++digits >= 6) {
				for (uint32_t j = k - (digits - 1); j < k; j++) {
					line[j] = '#';
				}
				c = '#';
			}
		} else {
			digits = 0;
		}
		line[k++] = (char)c;
	}
}

static void
send_at(const char *cmd)
{
	static uint32_t pkt[64];
	uint32_t len = (uint32_t)strlen(cmd);

	pkt[0] = 0;
	pkt[1] = 16 + len;
	pkt[2] = 12u | ((uint32_t)(at_seq++ & 0x7fff) << 16) | (1u << 31);
	pkt[3] = 0;
	memcpy(&pkt[4], cmd, len);
	int ok = ring_put(5, pkt, 16 + len) == 0;

	at_busy = ok;
	at_busy_t = at_t;

	if (at_quiet_send) {
		at_quiet_send = 0;
		printf("LAPIS AT >: %s (digits not said) -> %s\n", strncmp(cmd, "ATD", 3) == 0 ? "ATD" : "AT+VTS",
		    ok ? "sent" : "NOT sent");
	} else if (!modem_quiet || strcmp(cmd, "AT+CLCC\r") != 0 || !ok) {
		printf("LAPIS AT >: %.*s -> %s\n", (int)(len - 1), cmd, ok ? "sent" : "NOT sent");
	}
}
/*
 * k272: MIPC (libmipc.so): header {u32 0x24541984, u16 pad[2], u8 sim_ps_id (1), u8 flag, u16 msg_id, u16 txid,
 * u16 payload length}, then TLVs {u16 type, u16 len, value}, each padded to 8 bytes.
 */
static uint8_t mipc_buf[1100];
static uint32_t mipc_len;
static uint16_t mipc_txid = 0x100, mipc_seq, mipc_want_tx;
static int mipc_result = -1, mipc_got_cnf;

static void
mipc_tlv(uint16_t type, uint16_t len, const void *v)
{
	uint8_t *p = mipc_buf + 16 + mipc_len;

	if (16 + mipc_len + 4 + len + 8 > sizeof(mipc_buf)) {
		return;
	}
	memcpy(p, &type, 2);
	memcpy(p + 2, &len, 2);
	memset(p + 4, 0, (4u + len + 7u) & ~7u);
	if (v != NULL) {
		memcpy(p + 4, v, len);
	}
	mipc_len += (4u + len + 7u) & ~7u;
}

static void
mipc_u8(uint16_t type, uint8_t v)
{
	mipc_tlv(type, 1, &v);
}

static void
mipc_u32(uint16_t type, uint32_t v)
{
	mipc_tlv(type, 4, &v);
}

static void
mipc_begin(void)
{
	mipc_len = 0;
}

static int mipc_hdr_sim = 1;     /* k365: sim_ps_id (0xff for INTERNAL_REGISTER_CMD, the CMD's for a RSP) */
static int mipc_hdr_tx = -1;    /* k365: >= 0: a RSP with the CMD's txid, no CNF waited for */

static void
mipc_send(uint16_t msg_id, const char *what)
{
	static uint32_t pkt[(16 + sizeof(mipc_buf)) / 4];
	uint8_t *h = mipc_buf;
	uint32_t magic = 0x24541984u;
	int rsp = mipc_hdr_tx >= 0;
	uint16_t tx = rsp ? (uint16_t)mipc_hdr_tx : mipc_txid++, plen = (uint16_t)mipc_len;

	memset(h, 0, 16);
	memcpy(h, &magic, 4);
	h[8] = (uint8_t)mipc_hdr_sim;   /* sim_ps_id: SIM 1, as the RIL (k365: or as set) */
	mipc_hdr_sim = 1;
	mipc_hdr_tx = -1;
	memcpy(h + 10, &msg_id, 2);
	memcpy(h + 12, &tx, 2);
	memcpy(h + 14, &plen, 2);
	pkt[0] = 0;
	pkt[1] = 16 + 16 + mipc_len;
	pkt[2] = 215u | ((uint32_t)(mipc_seq++ & 0x7fff) << 16) | (1u << 31);
	pkt[3] = 0;
	memcpy(&pkt[4], mipc_buf, 16 + mipc_len);
	if (!rsp) {
		mipc_want_tx = tx;
		mipc_got_cnf = 0;
		mipc_result = -1;
	}
	int ok = ring_put(5, pkt, 16 + 16 + mipc_len) == 0;

	if (!rsp) {
		at_busy = ok;           /* the next step waits for the CNF (or 8 s) */
		at_busy_t = at_t;
	}
	printf("LAPIS MIPC >: %s (%#x, txid %#x, %u bytes of TLVs) -> %s\n", what, msg_id, tx, mipc_len, ok ? "sent" : "NOT sent");
}

/*
 * k283: Android's RIL sends DATA_SET_CONFIG_REQ (0x0211) before every data call (logcat tag "AT", 2026-12-14 data
 * off/on): TLV 0x0100 = 1 with mobile data on (0 when it is switched off), 0x0101 = 0, 0x0103 = 0, one byte each.
 * We never sent it: the PDN came up, but the modem may treat mobile data as off and pass no packets.
 */
static void
mipc_set_config(void)
{
	mipc_begin();
	mipc_u8(0x0100, 1);
	mipc_u8(0x0101, 0);
	mipc_u8(0x0103, 0);
	mipc_send(0x0211, "DATA_SET_CONFIG_REQ (mobile data on)");
}

static void
mipc_data_allow(void)
{
	mipc_begin();
	mipc_send(0x020d, "DATA_SET_DATA_ALLOW_REQ");
}

static void
mipc_act_call(const char *apn, int auth)
{
	static uint8_t prof[672];
	size_t n = strlen(apn);

	mipc_begin();
	if (auth) {
		mipc_tlv(0x8106, 9, "internet");
		mipc_tlv(0x8107, 9, "internet");
	}
	mipc_u32(0x010f, 0);
	mipc_u8(0x0108, 0x7f);
	mipc_tlv(0x0101, (uint16_t)(n + 1), apn);
	mipc_u32(0x0109, 0x7ffdffffu);
	mipc_u32(0x0102, 1);            /* apn type: default */
	mipc_u8(0x010a, 0);
	mipc_u8(0x0103, 3);             /* IPV4V6 */
	mipc_u32(0x010c, 0);
	mipc_u8(0x0104, 3);             /* roaming: IPV4V6 */
	memset(prof, 0, sizeof(prof));
	prof[1] = (uint8_t)n;
	memcpy(prof + 4, apn, n < sizeof(prof) - 5 ? n : sizeof(prof) - 5);
	mipc_tlv(0x010d, sizeof(prof), prof);
	mipc_send(0x0201, auth ? "DATA_ACT_CALL_REQ (user/password)" : "DATA_ACT_CALL_REQ");
}

static void
mipc_ims_call(void)
{
	static uint8_t prof[672];

	mipc_begin();
	mipc_u32(0x010f, 0);
	mipc_u8(0x0108, 0x7f);
	mipc_tlv(0x0101, 4, "ims");
	mipc_u32(0x0109, 0x7ffdffffu);
	mipc_u32(0x0102, 2);            /* apn type: ims (data_cap4) */
	mipc_u8(0x010a, 3);
	mipc_u8(0x0103, 3);             /* IPV4V6 (Android's profile says IPv6: the network picks) */
	mipc_u32(0x010c, 0);
	mipc_u8(0x0104, 3);
	memset(prof, 0, sizeof(prof));
	prof[1] = 3;
	memcpy(prof + 4, "ims", 3);
	mipc_tlv(0x010d, sizeof(prof), prof);
	mipc_send(0x0201, "DATA_ACT_CALL_REQ (k362: the ims PDN)");
	ims_act_tx = mipc_want_tx;
}

/*
 * k365: k364 RESULT: config + ims APN before radio on, all OK, attached (AcT 13), still +CIREG: 2,0,0, no ims PDN.
 * Android's boot (adb radio log, MIPC dumps): first it registers for the modem's commands (INTERNAL_REGISTER_CMD_REQ
 * 0x030b, sim 0xff, TLV 0x0100 u16 = a CMD id; 11 of them, 0x8305 among them) and sends APN_SET_PROFILE_STATUS_REQ
 * 0x010b (TLV 0x0101 u8 1). When its ims PDN is up the modem asks for two IPsec SPIs: INTERNAL_EIPSPI_CMD 0x8305
 * (sim 0x11; 0x0106 min 0x100, 0x0107 max 0x0fffffff, 0x0100 u32 index 0/1, 0x0101 u32 0, 0x8102 / 0x8103 the two
 * addresses, 0x0104 u8 50 = ESP, 0x0105 u8 0) and the RIL answers INTERNAL_EIPSPI_RSP 0x8306 (same sim and txid;
 * 0x0100 u32 index, 0x0101 u8 0, 0x8102 u32 the SPI); registered 0.6 s later. Now: both before radio on, and every
 * EIPSPI_CMD answered with a fresh SPI in the range.
 */
static void
mipc_register_cmd(uint16_t cmd)
{
	mipc_begin();
	mipc_tlv(0x0100, 2, &cmd);
	mipc_hdr_sim = 0xff;
	mipc_send(0x030b, "INTERNAL_REGISTER_CMD_REQ (k365)");
}

/*
 * k366: k365 RESULT: REGISTER_CMD and PROFILE_STATUS both result 0, still no ims PDN and no EIPSPI_CMD; and we get no
 * MIPC indication at all (Android gets hundreds: NW_SIGNAL_IND, IMS_STATE_IND ...). Android's very first MIPC
 * messages (rild and mnld): INTERNAL_TEST_REQ 0x0305 (no TLVs, sim 0xff), then INTERNAL_OPEN_REQ 0x0301 (sim 0xff;
 * 0x0100 u32 2, 0x0101 the port's name "/dev/ttyCMIPC1" NUL-terminated, 0x0102 u8 1); CNF 0x0302 result 0. Without
 * an open client the modem may take it there is no AP side for IMS. Now: TEST and OPEN first (our port: MIPC0).
 * Indications are said once per id (IMS ones 0x4axx always).
 */
static void
mipc_open(int step)
{
	static const char port[] = "/dev/ttyCMIPC0";

	mipc_begin();
	mipc_hdr_sim = 0xff;
	if (step == 0) {
		mipc_send(0x0305, "INTERNAL_TEST_REQ (k366)");
		return;
	}
	mipc_u32(0x0100, 2);
	mipc_tlv(0x0101, sizeof(port), port);
	mipc_u8(0x0102, 1);
	mipc_send(0x0301, "INTERNAL_OPEN_REQ (k366: our MIPC client)");
}

/*
 * k368: the APN list as Android's RIL sends it (libmtkmipc-ril.so RmmDcEventHandler::requestSyncApnTable /
 * fillMipcApnItem, libmipc.so mipc_msg_add_array / add_idx; checked against the boot log's 1176-byte message):
 * APN_ADD_PROFILE_LIST_REQ 0x0113 = TLV 0x0100 u8 count, a 16-byte array header {u16 0x8101, u16 0, u32 0, u32 0,
 * u16 first element type, u16 count}, then one TLV per profile (types 0x10000 - count ... 0xffff, 284 bytes each,
 * mipc_apn_profile_v2_struct4): +0x00 u32 profile id, +0x0c apn[100], +0x70 u32, +0x74 user[64], +0xb4 password[64],
 * +0xf4 u32 bearer bitmask, +0xf8 u32 MIPC apn type (RmmDcUtility::getMipcApnType: default 1, ims 2), +0xfc u8
 * protocol (IP 1, IPV6 2, IPV4V6 3), +0xfd u8 roaming protocol, +0xfe u8 auth type, +0x100 u8 enabled, +0x104
 * max conns, +0x108 max conns time, +0x10c wait time, +0x110, +0x114 mtu, +0x118. Android sends it after attach;
 * the modem opened its ims PDN 0.4 s later. Ours: the internet APN (cid 0's, profile 0, default) and "ims" (profile 2,
 * ims, IPv6 / roaming IP as Android's profile).
 */
static void
mipc_apn_list(void)
{
	static uint8_t item[284];
	unsigned n = data_apn[0] != 0 ? 2 : 1, i = 0;
	uint16_t first = (uint16_t)(0x10000u - n), hdr[8] = { 0x8101, 0, 0, 0, 0, 0, 0, 0 };

	mipc_begin();
	mipc_u8(0x0100, (uint8_t)n);
	hdr[6] = first;
	hdr[7] = (uint16_t)n;
	memcpy(mipc_buf + 16 + mipc_len, hdr, 16);
	mipc_len += 16;
	if (n == 2) {
		uint32_t v;

		memset(item, 0, sizeof(item));
		strlcpy((char *)item + 0x0c, data_apn, 100);
		v = 1;
		memcpy(item + 0xf8, &v, 4);     /* default */
		v = 0x7ffdffffu;
		memcpy(item + 0xf4, &v, 4);     /* k374: bearers as the data call's 0x0109 (0 = none: k373's call refused) */
		item[0xfc] = 3;
		item[0xfd] = 3;
		item[0x100] = 1;
		mipc_tlv(first + i++, sizeof(item), item);
	}
	{
		uint32_t v;

		memset(item, 0, sizeof(item));
		v = 2;
		memcpy(item + 0x00, &v, 4);     /* RIL_DATA_PROFILE_IMS */
		memcpy(item + 0x70, (uint32_t[]){ 1 }, 4);
		strlcpy((char *)item + 0x0c, "ims", 100);
		memcpy(item + 0xf8, &v, 4);     /* ims */
		memcpy(item + 0xf4, (uint32_t[]){ 0x7ffdffffu }, 4);    /* k374 */
		item[0xfc] = 2;
		item[0xfd] = 1;
		item[0x100] = 1;
		mipc_tlv(first + i++, sizeof(item), item);
	}
	mipc_send(0x0113, n == 2 ? "APN_ADD_PROFILE_LIST_REQ (k368: internet + ims)" : "APN_ADD_PROFILE_LIST_REQ (k368: ims)");
}

/*
 * k370: k369 RESULT: no AT answer at all from the first AT+ECFGGET on (EFUN=1 unanswered: no radio, no calls, no
 * data); IMS_SET_CONFIG type 1 mtk_ct_volte_support refused (result -1). k369's three changes (ECFGGET, the
 * ttyCMIPC1 port name, the config key) are reverted: k368 again.
 */
/*
 * k371: Android's boot sets the IMS features over MIPC, not AT: IMS_SET_CONFIG_REQ 0x0a00 with 0x0100 u32 0 (EIMSCFG)
 * and 0x0102 six bytes 01 01 01 01 01 01 (VoLTE, ViLTE, VoWiFi, ViWiFi, SMS, EIMS), answered result 0; ours so far was
 * only AT+EIMSCFG=1,1,0,0,1,1. This is k371's one change (k369's ECFGGET / ttyCMIPC1 / config key stay out).
 */
static void
mipc_ims_features(void)
{
	static const uint8_t on[6] = { 1, 1, 1, 1, 1, 1 };

	mipc_begin();
	mipc_u32(0x0100, 0);
	mipc_tlv(0x0102, sizeof(on), on);
	mipc_send(0x0a00, "IMS_SET_CONFIG_REQ (k371: EIMSCFG 1,1,1,1,1,1 over MIPC, as Android)");
}

/*
 * k372: k371 RESULT: the IMS_SET_CONFIG CNF (0x0a01) said result 0; our parser skipped CNFs with an odd low byte
 * and printed -1 (fixed). Why no indication ever came: libmipc.so mipc_msg_register_ind_api sends
 * INTERNAL_REGISTER_IND_REQ 0x0307 {0x0100 u16 id} for each indication the client wants (Android's log does not show
 * it; it shows the 0x0309 unregisters). Now the IMS ones Android gets: IMS_STATE 0x4a01, IMS_PDN 0x4a03, IMS_REG
 * 0x4a05, IMS_SIP_REG_INFO 0x4a06, IMS_VOPS 0x4a07.
 */
static void
mipc_register_ind(uint16_t ind)
{
	mipc_begin();
	mipc_hdr_sim = 0xff;
	mipc_tlv(0x0100, 2, &ind);
	mipc_send(0x0307, "INTERNAL_REGISTER_IND_REQ (k372)");
}

/*
 * k373: k372 RESULT: with the indications registered the modem talks: IMS_VOPS_IND 1 (the network allows VoLTE),
 * IMS_STATE_IND 0, IMS_REG_IND not registered (0x0105 = 10, as Android's first +EIREG=0,0,0,0,0,10,0); no
 * IMS_PDN_IND. Android: APN_ADD_PROFILE_LIST 0x0113, APN_SET_IA, ..., DATA_SET_DATA_ALLOW 0x020d, and the modem's
 * IMS_PDN_IND 60 ms after the allow, then +EIREG=1. Ours sent the list long after the allow: now it is a data step
 * right before DATA_SET_DATA_ALLOW (one change).
 */
/*
 * k374: k373 RESULT: data BROKE: DATA_ACT_CALL after the list refused (result 0x1416f1, both tries); no IMS_PDN_IND.
 * The list's items had bearer bitmask (+0xf4) 0; the working data call sends 0x7ffdffff (0x0109). Now the items
 * carry that too (one change; the list stays right before DATA_SET_DATA_ALLOW).
 */
static void
mipc_profile_status(void)
{
	mipc_begin();
	mipc_u8(0x0101, 1);
	mipc_send(0x010b, "APN_SET_PROFILE_STATUS_REQ 1 (k365)");
}

static void
mipc_eipspi_rsp(uint8_t sim, uint16_t tx, uint32_t idx, uint32_t lo, uint32_t hi)
{
	static uint32_t salt = 0x9e3779b9u;
	uint64_t now;
	uint32_t spi;

	absolutetime_to_nanoseconds(mach_absolute_time(), &now);
	salt = salt * 1664525u + 1013904223u + (uint32_t)now + idx;
	if (hi <= lo) {
		lo = 0x100;
		hi = 0x0fffffff;
	}
	spi = lo + salt % (hi - lo);
	mipc_begin();
	mipc_u32(0x0100, idx);
	mipc_u8(0x0101, 0);
	mipc_tlv(0x8102, 4, &spi);
	mipc_hdr_sim = sim;
	mipc_hdr_tx = tx;
	mipc_send(0x8306, "INTERNAL_EIPSPI_RSP (k365: an IPsec SPI for the modem's IMS)");
	printf("LAPIS IMS: k365: SPI for index %u given (range %#x-%#x)\n", idx, lo, hi);
}

/*
 * k314: the UL stall (k287-k313, at weak signal / 5G<->LTE changes, PWR_NOTRDY q0 just before) with no AP-side cure:
 * the AP hw reset made the modem assert (k300). Let the modem reset its own side instead: at the 2nd stall event the
 * data call goes off (MIPC DATA_DEACT_CALL_REQ 0x0203: TLV 0x0101 u8 = the call's id from ACT_CALL_CNF TLV 0x0100,
 * 0x0102 u8 = cause, as the RIL's RmmDcEventHandler::deactivateDataCall) and on again (config, allow, act). en1 gets
 * the new address. lapisdp_pdn=N: at most N cycles a boot (0 = off).
 */
static volatile int dp_pdn_cycle;
static unsigned dp_pdn_cycles, dp_pdn_max = 0, dp_pdn_at_stall;     /* k315: off (k314: the modem cycled the call, the UL stayed stuck) */
static int dp_pdn_t, dp_call_id;

static void
mipc_deact_call(void)
{
	mipc_begin();
	mipc_u8(0x0101, (uint8_t)dp_call_id);
	mipc_u8(0x0102, 1);
	mipc_send(0x0203, "DATA_DEACT_CALL_REQ (k314: UL stall)");
}

/*
 * k273: DPMAIF v3, the AP<->modem packet engine (MediaTek eccci/hif/ccci_dpmaif_{drv_v3,drv_com,com,bat}.c, ported
 * step by step). Android starts it at BOOT_WAITING_FOR_HS1 (after the modem's start call, before the handshake):
 * drv3_start (infra_ao 0x208 bit 15, SRAM clear, CG_EN, the modem bus remap, interrupt masks), rxq0 (PIT), the BAT
 * and the fragment BAT, txq0 (DRB), init done, clear IP busy. Rings and buffers here live in 4 MB of DRAM at
 * 0xe8000000 (between md_mem_usage blocks; the FDT lets DPMAIF's pools sit anywhere in 0x40000000-0xf0000000; no
 * IOMMU: physical addresses), mapped non-cached. No interrupts: the PIT write index is polled. Test: after the
 * DATA_ACT_CALL CNF, one DNS query (UDP 53) from our address to the first DNS server on channel 1 (ccmni1), and
 * every packet that comes back said (its first bytes).
 */
#define DP_PA           0x130000000ULL   /* k332: above 4 GB as Android's (0x1_2fexxxxx); k273-k331: 0xe8000000 */
#define DP_EXT(a)       ((uint32_t)(((uint64_t)(a) >> 32) & 0xff))
#define DP_SIZE         0x400000u
#define DP_PIT_OFF      0x0u            /* 2048 x 16 B */
#define DP_PIT_N        2048u
#define DP_BAT_OFF      0x8000u         /* 1024 x 8 B */
#define DP_BAT_N        1024u
#define DP_FRG_OFF      0xa000u         /* 256 x 8 B */
#define DP_FRG_N        256u
#define DP_DRB_OFF      0x10000u        /* k322: 2048 x 8 B per txq, as Android (k273-k321: 256 at 0xb000) */
#define DP_DRB_N        2048u
#define DP_DRB_STRIDE   0x4000u
#define DP_TX_SLOTS     128u            /* k322: TX slots per txq, slot = (DRB index / 2) % 128 */
#define DP_TX_INFLIGHT  504u            /* k322: at most this many DRB words queued (126 packets: the 128 slots) */
#define DP_TXB_OFF      0xe000u         /* one TX packet (k277: after the four DRB rings) */
#define DP_BUF_OFF      0x100000u       /* BAT buffers, 2 KB each */
#define DP_FBUF_OFF     0x300000u       /* fragment BAT buffers, 2 KB each */
#define DP_TXS_OFF      0x380000u       /* k285: en1's TX packets: 128 slots of 2 KB, slot = DRB index / 2 */

static int dp_on;
static void dp_regs(const char *when);
static volatile uint32_t *dp_ifr;
static volatile uint8_t *dp_mem;
static volatile uint32_t *dp_ao_ul, *dp_ao_dl, *dp_pd_ul, *dp_pd_dl, *dp_pd_misc, *dp_dl_sram, *dp_ul_sram, *dp_misc_sram;
static uint32_t dp_pit_rd, dp_drb_wr, dp_rx_said, dp_last_wr = ~0u, dp_last_ul = ~0u;
static uint8_t dp_ip[4], dp_dns[4], dp_dns2[4];
static volatile int dp_cell;    /* k285: en1 owns DPMAIF's RX and TX (no more tests; the modem loop leaves the PIT alone) */
static uint64_t dp_cell_tx, dp_cell_rx, dp_cell_tx_drop, dp_cell_rx_drop, dp_cell_trim, dp_rx_bytes;
static uint32_t dp_pit_seq, dp_pit_seq_said, dp_pit_seq_same_rd, dp_pit_seq_polls; static unsigned long long dp_pit_seq_waits;
static int dp_pit_seq_on = 1;            /* k321: check the PIT seq as Android (lapisdp_pitseq=0: k320) */
static int dp_ack_q = 1;                 /* k323: TCP ACKs on txq1 (lapisdp_ackq=0: k322) */
static int dp_blk_clk = 1;               /* k318: open ifrao_cldmabclk (lapisdp_blkclk=0: k317) */
static int dp_pwr_mask = 0;              /* k333: 0 (the poll does Android's mask/unmask); */ /* k317 was 1: */              /* k317: MD_PWR_NOTRDY masked (lapisdp_pwrmask=0: k316) */
static unsigned long long dp_arb_rearm;
static int dp_isr = 1;                   /* k333: Android's UL ISR emulated in the poll */
static unsigned long long dp_isr_done, dp_isr_pwr, dp_isr_err;
static int dp_blk4 = 1;                  /* k330: a packet fills a 32-byte DRB block (msg + 3 payload DRBs); 0 = k329 */
static unsigned long long dp_blk4_n;
static int dp_arb1_clear = 0;            /* k340: at a stall, ARB1's low bits cleared (lapisdp_arb1clr=0: off) */ /* k341: 0 (k340: writes do not change it) */
static int dp_arb1 = 1;                  /* k329: UL_CHNL_ARB1 0x3f00 as Android (lapisdp_arb1=0: k328) */
static unsigned long long dp_arb1_set;
static int dp_ack_all = 0;               /* k327: per-send UL ack of unmasked bits only (1 = k326's all ones) */
static int dp_arb_idle = 0;              /* k326: off (k325's wait deadlocked: the engine waits ON the cleared queue); k324: ARB0 re-armed only with the UL engine idle (lapisdp_arbidle=0: k323) */  /* k317: sends that found ARB0 q0 off */
/*
 * k348: no per-send ARB0 any more. The modem's lhif_drv_ul_enable(0) (UL sleep) writes ARB0 = 0, checks the txqs'
 * pending counts (MD 0xc022dde0-0xc022ddf0 = pd_ul +0xde0..), and only with none pending turns the UL path off
 * (0xb1206000 bit 4); lhif_drv_ul_enable(1) (wake-up, on our doorbell) turns it on and writes its copy back to ARB0.
 * k347: with k346's pre-boot write that copy is 0xf0f (ARB0 0xf0f through the whole boot). Our re-arm forced the
 * engine on while the modem's UL side was asleep: a transfer started then never ends (the stall, STA2 not idle).
 * k334 tried without it when the copy was still 0 (one batch per kick). lapisdp_kick=0x27: k347.
 */
static unsigned dp_kick_mask = 0x26;     /* k348 (k335-k347: 0x27) */ /* k335: ARB0 per send again (k334 without it: one batch per kick) */ /* k334: 0x26 */     /* k334: no per-send ARB0 (Android: ARB0 0, ARB1 0x3f00 while data works) */ /* k333: 0x27 */     /* k333: no per-send UL ack (the poll acks as Android's ISR) */ /* k328: 0x37 */     /* k328: no per-send CG_EN 0x7f (Android live: the modem keeps it at 2); */ /* k315: per-send writes, see lapis_dp_transmit; k316: all again (k315 without ARB0: one batch per watchdog kick) */
static int modem_no_sleep = 0;          /* k316: AT+ESLP=0 after radio on; k318: off unless lapismodem_sleep=0 */

static int dp_tx_kicks = 1;      /* k292: 0 = sends as Android: UL MD/PWR not ready (0x8401) at once; k293: 1 again */
static volatile int dp_ul_reset;  /* k293: set by the stall watchdog, done by the next send (under cell_lock) */
static int dp_ul_reinit_on;          /* k295: the k293 txq0 re-init, off */
static unsigned dp_call_drops, dp_call_said;   /* k295: data held during a call */
static unsigned dp_ul_resets;

static int dp_have_ip, dp_tx_t = -1, dp_tx_n, dp_ccmni = 1;
/* k280: the DRB channel id tried per DNS+ping pair (the PDN's ccmni first) */
static const uint8_t dp_ch_list[6] = { 1, 1, 0, 2, 1, 1 };
#define DP_CH() ((uint32_t)dp_ch_list[(dp_tx_n / 2) % 6])

#define DPR(b, o)       ((b)[(o) / 4])
#define DPW(b, o, v)    ((b)[(o) / 4] = (v))

static int
dp_wait_clear(volatile uint32_t *b, uint32_t o, uint32_t bit, const char *what)
{
	for (int i = 0; i < 100000; i++) {
		if (!(DPR(b, o) & bit)) {
			return 0;
		}
	}
	printf("LAPIS DPMAIF: %s: bit %#x still set (%#x)\n", what, bit, DPR(b, o));
	return -1;
}

static void
dp_bus_remap(void)
{
	static const uint32_t off[8] = { 0x0c, 0x10, 0x14, 0x18, 0x1c, 0x20, 0x24, 0x28 };
	static const uint32_t en[8] = { 0x100401, 0x100401, 0x100401, 0x100401, 0x100401, 0x1, 0, 0 };
	uint64_t t = 0xd0000000ULL;     /* md_mem_usage: the modem's memory at the AP (FDT mblock 34) */

	for (int i = 0; i < 8; i++) {
		uint32_t v = (uint32_t)(((t >> 24) & 0x3fe) + (((t + 0x2000000) >> 14) & (0x3feu << 10)) +
		    (((t + 0x4000000) >> 4) & (0x3feu << 20)));

		DPW(dp_misc_sram, off[i], v | en[i]);
		t += 0x2000000ULL * 3;
	}
}

static int
dp_dl_add(uint32_t o, uint32_t v, const char *what)
{
	if (dp_wait_clear(dp_pd_dl, o, 1u << 31, what)) {
		return -1;
	}
	DPW(dp_pd_dl, o, v | (1u << 31));
	return 0;
}

static int
dp_bat_init(uint32_t extra, const char *what)
{
	if (dp_wait_clear(dp_pd_dl, 0x00, 1u << 31, what)) {
		return -1;
	}
	DPW(dp_pd_dl, 0x00, extra | (1u << 31));
	return dp_wait_clear(dp_pd_dl, 0x00, 1u << 31, what);
}

static void
dp_bat_base_size(uint64_t pa, uint32_t n)
{
	DPW(dp_pd_dl, 0x08, (uint32_t)pa);
	DPW(dp_pd_dl, 0x0c, (DPR(dp_pd_dl, 0x0c) & ~0xff00ffffu) | ((uint32_t)(pa >> 8) & 0xff000000u) | n);
}

static void
dp_start(void)
{
	volatile uint32_t *ifr = reg_map(0x10001000);
	uint32_t v;

	dp_ifr = ifr;

	if ((ifr[0xc8 / 4] >> 26) & 1) {
		ifr[0xc4 / 4] = 1u << 26;       /* ifrao_dpmaif_main on (clr) */
	}
	if ((ifr[0xe8 / 4] >> 17) & 1) {
		ifr[0xe4 / 4] = 1u << 17;       /* ifrao_dpmaif_26m on */
	}
	/*
	 * k318: the DPMAIF node's third clock: clocks = <ifrao 0x0a> (dpmaif_main), <ifrao 0x05>, <ifrao 0x0c> (dpmaif_26m);
	 * ifrao index 5 is ifrao_cldmabclk (CG2 sta 0xac bit 3, clr 0xa8), "infra-dpmaif-blk-clk", which Android's
	 * dpmaif_set_clk(1) opens and we never did. Said before and after.
	 */
	printf("LAPIS DPMAIF: k318: CG2 %#x (cldma bclk %s)\n", ifr[0xac / 4], (ifr[0xac / 4] >> 3) & 1 ? "GATED" : "on");
	if (dp_blk_clk && ((ifr[0xac / 4] >> 3) & 1)) {
		ifr[0xa8 / 4] = 1u << 3;
		printf("LAPIS DPMAIF: k318: cldma bclk opened: CG2 %#x\n", ifr[0xac / 4]);
	}
	if (((ifr[0xc8 / 4] >> 26) & 1) || ((ifr[0xe8 / 4] >> 17) & 1)) {
		printf("LAPIS DPMAIF: a clock gate stays closed (CG3 %#x CG4 %#x): not started\n", ifr[0xc8 / 4], ifr[0xe8 / 4]);
		return;
	}
	if (dp_mem == NULL) {
		dp_mem = (volatile uint8_t *)ml_io_map_wcomb((vm_offset_t)DP_PA, DP_SIZE);
	}
	if (dp_mem == NULL) {
		printf("LAPIS DPMAIF: %#llx not mapped\n", DP_PA);
		return;
	}
	if (dp_ao_ul == NULL) {
		dp_ao_ul = (volatile uint32_t *)ml_io_map(0x10014000, 0x1000);
	}
	dp_ao_dl = dp_ao_ul + 0x400 / 4;
	if (dp_pd_ul == NULL) {
		dp_pd_ul = (volatile uint32_t *)ml_io_map(0x1022d000, 0x1000);
	}
	dp_pd_dl = dp_pd_ul + 0x100 / 4;
	dp_pd_misc = dp_pd_ul + 0x400 / 4;
	dp_dl_sram = dp_pd_ul + 0xc00 / 4;
	dp_ul_sram = dp_pd_ul + 0xd00 / 4;
	dp_misc_sram = dp_pd_ul + 0xe00 / 4;
	printf("LAPIS DPMAIF: start: CODA %#x, infra_ao+0x208 %#x\n", DPR(dp_pd_misc, 0x6c), ifr[0x208 / 4]);

	/* rings and buffers */
	for (uint32_t o = 0; o < DP_BUF_OFF; o += 4) {
		*(volatile uint32_t *)(dp_mem + o) = 0;
	}
	for (uint32_t i = 0; i < DP_BAT_N; i++) {
		volatile uint32_t *e = (volatile uint32_t *)(dp_mem + DP_BAT_OFF + 8 * i);

		e[0] = (uint32_t)(DP_PA + DP_BUF_OFF + 2048u * i);
		e[1] = DP_EXT(DP_PA + DP_BUF_OFF + 2048u * i);
	}
	for (uint32_t i = 0; i < DP_FRG_N; i++) {
		volatile uint32_t *e = (volatile uint32_t *)(dp_mem + DP_FRG_OFF + 8 * i);

		e[0] = (uint32_t)(DP_PA + DP_FBUF_OFF + 2048u * i);
		e[1] = DP_EXT(DP_PA + DP_FBUF_OFF + 2048u * i);
	}

	/* drv3_start: drv3_infra_ao_com_set, drv3_common_hw_init, drv3_intr_hw_init */
	ifr[0x208 / 4] |= 1u << 15;
	DPW(dp_pd_misc, 0x94, DPR(dp_pd_misc, 0x94) | 1);
	if (dp_wait_clear(dp_pd_misc, 0x94, 1, "SRAM clear")) {
		return;
	}
	DPW(dp_pd_misc, 0x68, 0x7f);
	dp_bus_remap();
	DPW(dp_ao_ul, 0x8c, (1u << 9) | (1u << 10) | (1u << 15) | (1u << 16));
	DPW(dp_pd_dl, 0xa8, 0xff);
	DPW(dp_pd_misc, 0x00, 0xffffffffu);
	v = (0x1fu << 20) | (0x1fu << 15) | 0xfu;               /* AP_UL_L2INTR_En_Msk */
	DPW(dp_ao_ul, 0x84, v);
	DPW(dp_ao_ul, 0x88, ~v);
	DPW(dp_pd_misc, 0x50, 0xffffffffu);
	DPW(dp_ao_ul, 0x94, 0x41);                              /* AP_DL_L2INTR_En_Msk: MTU error + queue done */
	DPW(dp_ao_ul, 0x98, ~0x41u);
	DPW(dp_pd_misc, 0x60, 0xffffffffu);
	DPW(dp_ao_ul, 0x9c, 0);
	if (dp_pwr_mask) {
		/*
		 * k317: Android's drv3_isr0 masks MD_PWR_NOTRDY (bits 15-19) the first time it fires and keeps it masked
		 * until a queue-done; with no interrupt handler ours stayed unmasked and pending between sends, and the UL
		 * queue stopped (ARB0 cleared) after every send (k274-k316). Keep it masked, as Android does in practice.
		 */
		DPW(dp_ao_ul, 0x88, 0x1fu << 15);
	}
	printf("LAPIS DPMAIF: masks dl %#x ul %#x\n", DPR(dp_ao_ul, 0x90), DPR(dp_ao_ul, 0x80));
	/* k278: dpmaif_wakeup_source_init: INFRA_DPMAIF_CTRL_REG (infra_ao+0xc00) |= IP busy mask (3 << 12), clear bit 13 */
	v = ifr[0xc00 / 4];
	ifr[0xc00 / 4] = (v | (3u << 12)) & ~(1u << 13);
	printf("LAPIS DPMAIF: infra_ao+0xc00 %#x -> %#x\n", v, ifr[0xc00 / 4]);

	/* rxq0 (dpmaif_rxq_hw_init, v3) */
	v = DPR(dp_dl_sram, 0x00);
	v = (v & ~0xffffffffu) | (1u << 16) | ((64u / 16) << 8) | 64u;  /* bid maxcnt 1, remain min 64 B, chk rb pit 64 */
	DPW(dp_dl_sram, 0x00, v);
	v = DPR(dp_dl_sram, 0x0c);
	v = (v & ~(3u << 22)) | (1u << 23);                     /* 64 B packet align */
	DPW(dp_dl_sram, 0x0c, v);
	DPW(dp_dl_sram, 0x04, 3 * 1024 + 8);                    /* MTU */
	DPW(dp_dl_sram, 0x08, (DPR(dp_dl_sram, 0x08) & ~0xff000000u) | (124u << 24));
	DPW(dp_pd_dl, 0x0c, DPR(dp_pd_dl, 0x0c) | (1u << 22));  /* BAT cache */
	DPW(dp_dl_sram, 0x0c, DPR(dp_dl_sram, 0x0c) | (1u << 13));      /* PIT burst */
	DPW(dp_pd_dl, 0x28, (uint32_t)(DP_PA + DP_PIT_OFF));
	DPW(dp_pd_dl, 0x2c, (DPR(dp_pd_dl, 0x2c) & ~(0xff000000u | 0x3ffffu)) |
	    ((uint32_t)((DP_PA + DP_PIT_OFF) >> 8) & 0xff000000u) | DP_PIT_N);
	DPW(dp_pd_dl, 0x34, DPR(dp_pd_dl, 0x34) | 1);
	if (dp_wait_clear(dp_pd_dl, 0x20, 1u << 31, "PIT init")) {
		return;
	}
	DPW(dp_pd_dl, 0x20, (1u << 31) | 1);
	if (dp_wait_clear(dp_pd_dl, 0x20, 1u << 31, "PIT init done")) {
		return;
	}

	/* BAT and fragment BAT (dpmaif_bat_hw_init) */
	DPW(dp_dl_sram, 0x08, (DPR(dp_dl_sram, 0x08) & ~(0x1ff00u | 0xffu)) | ((1664u / 128) << 8));
	DPW(dp_dl_sram, 0x0c, (DPR(dp_dl_sram, 0x0c) & ~(0x3fu << 16)) | (62u << 16));
	dp_bat_base_size(DP_PA + DP_BAT_OFF, DP_BAT_N);
	DPW(dp_pd_dl, 0x0c, DPR(dp_pd_dl, 0x0c) & ~(1u << 16));
	if (dp_bat_init(1, "BAT init")) {
		return;
	}
	v = DPR(dp_dl_sram, 0x10);
	v = (v & ~((1u << 28) | (0xffu << 8) | 0xffu)) | (1u << 28) | ((1920u / 128) << 8) | 62u;
	DPW(dp_dl_sram, 0x10, v);
	dp_bat_base_size(DP_PA + DP_FRG_OFF, DP_FRG_N);
	DPW(dp_pd_dl, 0x0c, DPR(dp_pd_dl, 0x0c) & ~(1u << 16));
	if (dp_bat_init((1u << 16) | 1, "FRG init")) {
		return;
	}
	DPW(dp_dl_sram, 0x0c, DPR(dp_dl_sram, 0x0c) | (1u << 31));     /* checksum on */
	if (dp_dl_add(0x04, (DP_FRG_N - 1) | (1u << 16), "FRG add") || dp_dl_add(0x04, DP_BAT_N - 1, "BAT add")) {
		return;
	}
	DPW(dp_pd_dl, 0x0c, DPR(dp_pd_dl, 0x0c) | (1u << 16));
	if (dp_bat_init(1u << 16, "FRG enable")) {
		return;
	}
	DPW(dp_pd_dl, 0x0c, DPR(dp_pd_dl, 0x0c) | (1u << 16));
	if (dp_bat_init(0, "BAT enable")) {
		return;
	}

	/* k277: all four txqs as Android (its txq status 0xf), each a 256-entry DRB ring 0x800 apart; we send on 0 */
	for (uint32_t q = 0; q < 4; q++) {
		uint64_t drb = DP_PA + DP_DRB_OFF + DP_DRB_STRIDE * q;

		DPW(dp_ul_sram, 0x14 + 0x10 * q, (DPR(dp_ul_sram, 0x14 + 0x10 * q) & ~0xffffu) | (DP_DRB_N * 8 / 4));
		DPW(dp_ul_sram, 0x10 + 0x10 * q, (uint32_t)drb);
		DPW(dp_ul_sram, 0x14 + 0x10 * q, (DPR(dp_ul_sram, 0x14 + 0x10 * q) & ~0xff000000u) | ((uint32_t)(drb >> 32) << 24));
		DPW(dp_ao_ul, 0x1c, DPR(dp_ao_ul, 0x1c) | (1u << q) | (1u << (q + 8)));
	}

	/* ccci_drv3_hw_init_done, ccci_drv_clear_ip_busy */
	DPW(dp_pd_misc, 0x90, DPR(dp_pd_misc, 0x90) | 1);
	if (dp_wait_clear(dp_pd_misc, 0x90, 1, "SRAM sync")) {
		return;
	}
	DPW(dp_ao_ul, 0x00, 1);
	DPW(dp_ao_dl, 0x00, 1);
	v = DPR(dp_pd_misc, 0x60);
	if (v) {
		DPW(dp_pd_misc, 0x60, v);
	}
	dp_on = 1;
	dp_regs("after start");
	printf("LAPIS DPMAIF: started: PIT wr %u, BAT rd %u wr %u, UL ch0 %#x, ARB0 %#x, DL dbg %#x\n",
	    DPR(dp_dl_sram, 0x60) & 0x3ffff, DPR(dp_dl_sram, 0xd8) & 0xffff, DPR(dp_dl_sram, 0xdc) & 0xffff,
	    DPR(dp_ul_sram, 0xe0), DPR(dp_ao_ul, 0x1c), DPR(dp_pd_dl, 0xb4));
}

static uint16_t
dp_csum(const uint8_t *p, uint32_t n)
{
	uint32_t s = 0;

	for (uint32_t i = 0; i + 1 < n; i += 2) {
		s += ((uint32_t)p[i] << 8) | p[i + 1];
	}
	if (n & 1) {
		s += (uint32_t)p[n - 1] << 8;
	}
	while (s >> 16) {
		s = (s & 0xffff) + (s >> 16);
	}
	return (uint16_t)~s;
}

/* one IPv4/UDP DNS query ("A apple.com") to the first DNS server, on txq0 for ccmni dp_ccmni */
static void
dp_send_dns(void)
{
	static const uint8_t q[] = { 5, 'a', 'p', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0, 0, 1, 0, 1 };
	uint8_t p[128];
	uint32_t n = 20 + 8 + 12 + sizeof(q);
	uint16_t c;
	volatile uint32_t *drb = (volatile uint32_t *)(dp_mem + DP_DRB_OFF);
	uint32_t i0 = dp_drb_wr, i1 = (dp_drb_wr + 1) % DP_DRB_N;

	memset(p, 0, sizeof(p));
	p[0] = 0x45; p[2] = (uint8_t)(n >> 8); p[3] = (uint8_t)n;
	p[4] = 0x4c; p[5] = (uint8_t)(0x41 + dp_tx_n);         /* id */
	p[6] = 0x40;                                            /* DF */
	p[8] = 64; p[9] = 17;
	memcpy(p + 12, dp_ip, 4);
	memcpy(p + 16, dp_dns, 4);
	c = dp_csum(p, 20);
	p[10] = (uint8_t)(c >> 8); p[11] = (uint8_t)c;
	p[20] = 0xc3; p[21] = (uint8_t)(0x50 + dp_tx_n);        /* source port */
	p[23] = 53;
	p[24] = (uint8_t)((n - 20) >> 8); p[25] = (uint8_t)(n - 20);
	p[28] = 0x4c; p[29] = (uint8_t)(0x41 + dp_tx_n);        /* DNS id */
	p[30] = 0x01;                                           /* recursion desired */
	p[33] = 1;                                              /* one question */
	memcpy(p + 40, q, sizeof(q));
	for (uint32_t k = 0; k < n; k++) {
		dp_mem[DP_TXB_OFF + k] = p[k];
	}
	/* DRB message (dtyp 1, more follows, packet length; channel id = the ccmni) then the payload's DRB */
	drb[2 * i0] = 1u | (1u << 2) | (n << 16);
	drb[2 * i0 + 1] = DP_CH() << 16;
	drb[2 * i1] = 0u | ((uint32_t)((DP_PA + DP_TXB_OFF) >> 32) << 8) | (n << 16);
	drb[2 * i1 + 1] = (uint32_t)(DP_PA + DP_TXB_OFF);
	__asm__ volatile ("dsb sy" ::: "memory");
	dp_drb_wr = (i1 + 1) % DP_DRB_N;
	dp_tx_n++;
	if (dp_wait_clear(dp_pd_ul, 0xb0, 1u << 31, "DRB add")) {
		return;
	}
	DPW(dp_pd_ul, 0xb0, 4u | (1u << 31));                   /* 2 DRBs = 4 words */
	printf("LAPIS DPMAIF TX: DNS query %d (%u bytes) on channel %u -> DRB %u..%u, UL ch0 %#x\n", dp_tx_n, n, (uint32_t)dp_ch_list[((dp_tx_n - 1) / 2) % 6], i0, i1,
	    DPR(dp_ul_sram, 0xe0));
}

/* k274: an ICMP echo to 8.8.8.8 (a public address) on txq0 */
static void
dp_send_ping(void)
{
	uint8_t p[64];
	uint32_t n = 20 + 8 + 32;
	uint16_t c;
	volatile uint32_t *drb = (volatile uint32_t *)(dp_mem + DP_DRB_OFF);
	uint32_t i0 = dp_drb_wr, i1 = (dp_drb_wr + 1) % DP_DRB_N;
	static const uint8_t dst[4] = { 8, 8, 8, 8 };

	memset(p, 0, sizeof(p));
	p[0] = 0x45; p[3] = (uint8_t)n;
	p[4] = 0x50; p[5] = (uint8_t)dp_tx_n;
	p[8] = 64; p[9] = 1;
	memcpy(p + 12, dp_ip, 4);
	memcpy(p + 16, dst, 4);
	c = dp_csum(p, 20);
	p[10] = (uint8_t)(c >> 8); p[11] = (uint8_t)c;
	p[20] = 8;                                              /* echo request */
	p[24] = 0x4c; p[25] = 0x41; p[27] = (uint8_t)dp_tx_n;  /* id, seq */
	for (int k = 0; k < 32; k++) {
		p[28 + k] = (uint8_t)('a' + k % 26);
	}
	c = dp_csum(p + 20, n - 20);
	p[22] = (uint8_t)(c >> 8); p[23] = (uint8_t)c;
	for (uint32_t k = 0; k < n; k++) {
		dp_mem[DP_TXB_OFF + 0x800 + k] = p[k];
	}
	drb[2 * i0] = 1u | (1u << 2) | (n << 16);
	drb[2 * i0 + 1] = DP_CH() << 16;
	drb[2 * i1] = (DP_EXT(DP_PA) << 8) | (n << 16);
	drb[2 * i1 + 1] = (uint32_t)(DP_PA + DP_TXB_OFF + 0x800);
	__asm__ volatile ("dsb sy" ::: "memory");
	dp_drb_wr = (i1 + 1) % DP_DRB_N;
	dp_tx_n++;
	if (dp_wait_clear(dp_pd_ul, 0xb0, 1u << 31, "DRB add")) {
		return;
	}
	DPW(dp_pd_ul, 0xb0, 4u | (1u << 31));
	printf("LAPIS DPMAIF TX: ping %d to 8.8.8.8 (%u bytes) on channel %u -> DRB %u..%u\n", dp_tx_n, n, (uint32_t)dp_ch_list[((dp_tx_n - 1) / 2) % 6], i0, i1);
}

/* k274: the registers that say what DPMAIF did (interrupt status, DMA errors, UL/DL debug, the modem side) */
static void
dp_regs(const char *when)
{
	printf("LAPIS DPMAIF REGS %s:\n", when);
	dpmaif_dump("pd_misc", 0x1022d400, 0xa0);
	dpmaif_dump("pd_ul", 0x1022d000, 0x100);
	dpmaif_dump("pd_dl", 0x1022d100, 0x100);
	dpmaif_dump("ao_ul", 0x10014000, 0xa0);
	dpmaif_dump("ao_dl", 0x10014400, 0x80);
	dpmaif_dump("ao_md_dl", 0x10014800, 0x80);
	dpmaif_dump("dl_sram", 0x1022dc00, 0x100);
	dpmaif_dump("ul_sram", 0x1022dd00, 0x100);
	dpmaif_dump("pd_md_misc", 0x1022c000, 0x120);
}

/* k282: what Android left in DPMAIF (warm reboot from Android), read before anything here touches it */
static void __attribute__((unused))
dp_leftovers(void)
{
	volatile uint32_t *ifr = reg_map(0x10001000);
	uint32_t cg3 = ifr[0xc8 / 4], cg4 = ifr[0xe8 / 4];

	printf("LAPIS DPMAIF: k282: Android's leftovers: CG3 %#x (dpmaif_main %s), CG4 %#x (dpmaif_26m %s), infra_ao+0x208 %#x, "
	    "+0xc00 %#x\n", cg3, ((cg3 >> 26) & 1) ? "off" : "on", cg4, ((cg4 >> 17) & 1) ? "off" : "on", ifr[0x208 / 4],
	    ifr[0xc00 / 4]);
	if ((cg3 >> 26) & 1) {
		ifr[0xc4 / 4] = 1u << 26;
	}
	if ((cg4 >> 17) & 1) {
		ifr[0xe4 / 4] = 1u << 17;
	}
	if (((ifr[0xc8 / 4] >> 26) & 1) || ((ifr[0xe8 / 4] >> 17) & 1)) {
		printf("LAPIS DPMAIF: k282: clocks stay off: no dump\n");
		return;
	}
	printf("LAPIS DPMAIF REGS Android's leftovers:\n");
	dpmaif_dump("pd_misc", 0x1022d400, 0x100);
	dpmaif_dump("pd_ul", 0x1022d000, 0x100);
	dpmaif_dump("pd_dl", 0x1022d100, 0x100);
	dpmaif_dump("ao_ul", 0x10014000, 0x100);
	dpmaif_dump("ao_dl", 0x10014400, 0x100);
	dpmaif_dump("ao_md_dl", 0x10014800, 0x100);
	dpmaif_dump("dl_sram", 0x1022dc00, 0x100);
	dpmaif_dump("ul_sram", 0x1022dd00, 0x100);
	dpmaif_dump("misc_sram", 0x1022de00, 0x100);
	dpmaif_dump("pd_md_misc", 0x1022c000, 0x200);
}

/* k274: the PIT and the buffers read straight from memory (in case the write index register is not the one) */
static void
dp_scan(int t)
{
	static uint32_t last_pit = ~0u, last_buf = ~0u;
	uint32_t pit = 0, first = ~0u, buf = 0, fb = ~0u;

	for (uint32_t i = 0; i < DP_PIT_N; i++) {
		volatile uint32_t *e = (volatile uint32_t *)(dp_mem + DP_PIT_OFF + 16 * i);

		if (e[0] | e[1] | e[2] | e[3]) {
			pit++;
			if (first == ~0u) {
				first = i;
			}
		}
	}
	for (uint32_t i = 0; i < DP_BAT_N; i++) {
		uint8_t b0 = dp_mem[DP_BUF_OFF + 2048u * i];

		if (b0 != 0) {
			buf++;
			if (fb == ~0u) {
				fb = i;
			}
		}
	}
	for (uint32_t i = 0; i < DP_FRG_N; i++) {
		if (dp_mem[DP_FBUF_OFF + 2048u * i] != 0) {
			buf++;
		}
	}
	if (pit != last_pit || buf != last_buf) {
		printf("LAPIS DPMAIF SCAN: +%d0 ms: %u PIT entries not zero (first %d), %u buffers written (first %d)\n", t, pit,
		    (int)first, buf, (int)fb);
		if (first != ~0u) {
			volatile uint32_t *e = (volatile uint32_t *)(dp_mem + DP_PIT_OFF + 16 * first);

			printf("LAPIS DPMAIF SCAN: PIT %u: %08x %08x %08x %08x\n", first, e[0], e[1], e[2], e[3]);
		}
		if (fb != ~0u) {
			char hx[3 * 32 + 1];

			for (int k = 0; k < 32; k++) {
				snprintf(hx + 3 * k, 4, "%02x ", dp_mem[DP_BUF_OFF + 2048u * fb + k]);
			}
			printf("LAPIS DPMAIF SCAN: buffer %u: %s\n", fb, hx);
		}
		last_pit = pit;
		last_buf = buf;
	}
}

/* every 10 ms: new PIT entries said (and the buffers given back), the TX test on time */
static void
dp_poll(int t)
{
	uint32_t wr, ul, nb = 0, nf = 0, cnt = 0;

	if (!dp_on) {
		return;
	}
	static int regs_t = -1;

	static int isr_t = -1;

	if (t == 0 || t == 3000 || t == 6000) {
		char w[32];

		snprintf(w, sizeof(w), "loop +%d0 ms", t);
		dp_regs(w);
	}
	if (dp_cell) {
		return;         /* k285: en1's thread polls the PIT (lapis_dp_rx) */
	}
	if (t == isr_t) {
		printf("LAPIS DPMAIF: 10 ms after send %d: UL L2 status %#x, DL L2 status %#x, L1 %#x, ARB0 %#x, UL ch0 %#x\n",
		    dp_tx_n, DPR(dp_pd_misc, 0x00), DPR(dp_pd_misc, 0x50), DPR(dp_pd_misc, 0x10), DPR(dp_ao_ul, 0x1c),
		    DPR(dp_ul_sram, 0xe0));
	}
	if (dp_tx_t >= 0 && t >= dp_tx_t) {
		/* k276: k274 found ARB0 0x101 -> 0 and CG_EN 0x7f -> 2 by the first send, and UL status 0x8421 (q0 done,
		 * empty, MD not ready, MD power not ready): put them back, clear the status, read it 10 ms later */
		printf("LAPIS DPMAIF: before send %d: ARB0 %#x, CG_EN %#x, UL L2 status %#x, DL L2 status %#x, IP busy mask %#x, "
		    "AP IP busy %#x, infra_ao+0xc00 %#x\n", dp_tx_n + 1,
		    DPR(dp_ao_ul, 0x1c), DPR(dp_pd_misc, 0x68), DPR(dp_pd_misc, 0x00), DPR(dp_pd_misc, 0x50), DPR(dp_ao_ul, 0x9c),
		    DPR(dp_pd_misc, 0x60), dp_ifr ? dp_ifr[0xc00 / 4] : 0);
		/* k278: the modem's own DPMAIF set-up (20-30 s after boot) sets AO_UL_AP_DL_UL_IP_BUSY_MASK to 1 (UL busy
		 * masked: our UL cannot wake it = "MD power not ready"?): unmask as Android's drv3 init, clear AP IP busy */
		DPW(dp_pd_misc, 0x60, 0xffffffffu);
		DPW(dp_ao_ul, 0x9c, 0);
		DPW(dp_pd_misc, 0x68, 0x7f);
		DPW(dp_ao_ul, 0x1c, DPR(dp_ao_ul, 0x1c) | 0xf0fu);
		DPW(dp_pd_misc, 0x00, 0xffffffffu);
		DPW(dp_pd_misc, 0x50, 0xffffffffu);
		isr_t = t + 1;
		if (dp_tx_n % 2 == 0) {
			dp_send_dns();
		} else {
			dp_send_ping();
		}
		regs_t = t + 100;
		dp_tx_t = dp_tx_n < 12 ? t + 300 : -1;
	}
	if (t == regs_t) {
		char w[32];

		snprintf(w, sizeof(w), "1 s after send %d", dp_tx_n);
		dp_regs(w);
	}
	if (t % 5 == 0) {
		dp_scan(t);
	}
	wr = DPR(dp_dl_sram, 0x60) & 0x3ffff;
	ul = DPR(dp_ul_sram, 0xe0);
	if (ul != dp_last_ul) {
		printf("LAPIS DPMAIF: +%d0 ms: UL ch0 rd %u wr %u\n", t, ul >> 16, ul & 0xffff);
		dp_last_ul = ul;
	}
	if (wr != dp_last_wr) {
		printf("LAPIS DPMAIF: +%d0 ms: PIT wr %u (rd %u), BAT rd %u, DL dbg %#x\n", t, wr, dp_pit_rd,
		    DPR(dp_dl_sram, 0xd8) & 0xffff, DPR(dp_pd_dl, 0xb4));
		dp_last_wr = wr;
	}
	while (dp_pit_rd != wr && wr < DP_PIT_N && cnt < 64) {
		volatile uint32_t *e = (volatile uint32_t *)(dp_mem + DP_PIT_OFF + 16 * dp_pit_rd);
		uint32_t w0 = e[0], w1 = e[1], w2 = e[2], w3 = e[3];

		if (w0 & 1) {
			printf("LAPIS DPMAIF RX: PIT %u msg: channel %u, net %u, count %u, csum %u, err %u, seq %u (%08x %08x %08x %08x)\n",
			    dp_pit_rd, (w0 >> 16) & 0xff, (w0 >> 24) & 7, w1 & 0xffff, (w0 >> 2) & 3, (w0 >> 4) & 1, w3 & 0xff,
			    w0, w1, w2, w3);
		} else {
			uint32_t frag = (w0 >> 2) & 1, bid = ((w0 >> 3) & 0x1fff) | (((w3 >> 8) & 7) << 13), len = w0 >> 16;
			uint64_t pa = (uint64_t)w1 | ((uint64_t)(w2 & 0xff) << 32);
			char hx[3 * 48 + 1];
			uint32_t m = len < 48 ? len : 48;

			hx[0] = 0;
			if (pa >= DP_PA && pa + m <= DP_PA + DP_SIZE) {
				for (uint32_t k = 0; k < m; k++) {
					snprintf(hx + 3 * k, 4, "%02x ", dp_mem[pa - DP_PA + k]);
				}
			}
			if (dp_rx_said < 40) {
				printf("LAPIS DPMAIF RX: PIT %u data: %s bid %u, %u bytes at %#llx, seq %u: %s\n", dp_pit_rd,
				    frag ? "fragment" : "buffer", bid, len, pa, w3 & 0xff, hx);
				dp_rx_said++;
			}
			if (frag) {
				nf++;
			} else {
				nb++;
			}
		}
		dp_pit_rd = (dp_pit_rd + 1) % DP_PIT_N;
		cnt++;
	}
	if (cnt) {
		(void)dp_dl_add(0x24, cnt, "PIT add");
		if (nb) {
			(void)dp_dl_add(0x04, nb, "BAT add");
		}
		if (nf) {
			(void)dp_dl_add(0x04, nf | (1u << 16), "FRG add");
		}
	}
}

/*
 * k285: DPMAIF as en1's packet path (lapis_cell.c). TX: each IPv4 packet copied to its own 2 KB slot, a DRB message
 * (channel = the PDN's ccmni) and a DRB for the data, on txq0 as k284. RX: the PIT read from en1's thread; a data entry
 * after a message entry for the PDN's channel goes up as a packet; its BAT buffer and the PIT entries are given back.
 * Packets' contents are never logged.
 */
static void lapis_cell_attach(void);
static void lapis_cell_session(bool up, uint32_t address, uint32_t mask, uint32_t gateway, uint32_t dns1, uint32_t dns2, uint32_t mtu);

static bool
lapis_dp_ready(void)
{
	return dp_on && dp_cell;
}

/*
 * k293: k292 at 3-4 bars: ~2 MB/s, then the UL stalled for good at TX 25274 (rd 240 words, as k287's; kicks do
 * nothing). Re-initialise txq0 as Android's drv3_txq_hw_init(): arbitration and ready off, the engine's idle
 * waited for (UL DBG_STA2 bit 11), the DRB ring's size and base written again, the SRAM synced (pd_misc 0x90, as
 * ccci_drv3_hw_init_done), ready and arbitration on; then our write index from the hardware's read index and count.
 */
static void
dp_ul_reinit(void)
{
	uint64_t drb = DP_PA + DP_DRB_OFF;
	uint32_t before = DPR(dp_ul_sram, 0xe0), dbg = DPR(dp_pd_ul, 0x88), after;
	int idle = 0;

	DPW(dp_ao_ul, 0x1c, DPR(dp_ao_ul, 0x1c) & ~0x101u);
	for (int i = 0; i < 100000; i++) {
		if ((DPR(dp_pd_ul, 0x88) >> 11) & 1) {
			idle = 1;
			break;
		}
	}
	DPW(dp_ul_sram, 0x14, (DPR(dp_ul_sram, 0x14) & ~0xffffu) | (DP_DRB_N * 8 / 4));
	DPW(dp_ul_sram, 0x10, (uint32_t)drb);
	DPW(dp_ul_sram, 0x14, (DPR(dp_ul_sram, 0x14) & ~0xff000000u) | ((uint32_t)(drb >> 32) << 24));
	DPW(dp_pd_misc, 0x90, DPR(dp_pd_misc, 0x90) | 1);
	(void)dp_wait_clear(dp_pd_misc, 0x90, 1, "SRAM sync (UL re-init)");
	DPW(dp_pd_misc, 0x00, 0xffffffffu);
	DPW(dp_pd_misc, 0x60, 0xffffffffu);
	DPW(dp_ao_ul, 0x1c, DPR(dp_ao_ul, 0x1c) | 0x101u);
	after = DPR(dp_ul_sram, 0xe0);
	dp_drb_wr = (((after >> 16) + (after & 0xffff)) / 2) % DP_DRB_N;
	dp_ul_resets++;
	if (dp_ul_resets <= 20) {
		printf("LAPIS DPMAIF: UL re-init %u: UL ch0 %#x -> %#x, dbg %#x -> %#x (%s), our write index %u\n", dp_ul_resets,
		    before, after, dbg, DPR(dp_pd_ul, 0x88), idle ? "went idle" : "never idle", dp_drb_wr);
	}
}

/*
 * k297: the UL stalls (k287-k296) stop one txq for good, k291/k296 at a 5G <-> LTE change; no re-init moved it (k293).
 * Android has four txqs (drv3 inits all; ccmni sends ACKs on txq1). We set up all four in dp_start: at a stall, send
 * on the next txq whose ring is empty (q0/q2 use the k285 slots, q1/q3 the free 256 KB above them).
 */
#define DP_TXQ_SLOTS() (DP_TXS_OFF + ((dp_txq & 1) ? 0x40000u : 0u))
static uint32_t dp_txq, dp_txq_moves, dp_wr_q[4];
static unsigned long long dp_ack_sent;
static volatile unsigned dp_txq_move;

static void
dp_txq_next(unsigned stalls)
{
	for (uint32_t k = 1; k < 4; k++) {
		uint32_t q = (dp_txq + k) % 4, sta = DPR(dp_ul_sram, 0xe0 + 4 * q);

		if ((sta & 0xffff) == 0) {
			printf("LAPIS DPMAIF: UL stall %u on txq%u (%#x): sending on txq%u now (its state %#x, move %u)\n", stalls,
			    dp_txq, DPR(dp_ul_sram, 0xe0 + 4 * dp_txq), q, sta, dp_txq_moves + 1);
			dp_txq = q;
			dp_txq_moves++;
			dp_drb_wr = ((sta >> 16) / 2) % DP_DRB_N;
			return;
		}
	}
	printf("LAPIS DPMAIF: UL stall %u on txq%u: no other txq is empty\n", stalls, dp_txq);
}

/*
 * k324: the UL engine wedges busy (STA2 bit 11 = 0, every stall k287-k323) only in builds that re-arm ARB0; in k315
 * (no re-arm) every pause was the engine idle (STA2 0x01001bf0) waiting for ARB0. The modem/HW clears ARB0 when the
 * modem side is not ready; we re-armed it at once, maybe while the engine was still handling that. Re-arm only when
 * the engine says idle (pd_ul+0x88 bit 11, Android's drv3_ul_idle_check), spinning up to 2000 register reads; else leave it for
 * the next send or poll (counted).
 */
static unsigned long long dp_arb_busy, dp_arb_idle_wait;

/*
 * k325: per queue. k324 (re-arm only with the engine idle) went 20702 sends (k323: 4571), but under load the engine
 * was always busy serving txq1's ACKs, so txq0 was never re-armed and froze ~10 s before txq1 wedged. Now each used
 * queue (0, 1) is re-armed on its own bits only (rdy q, arb q+8; k292-k324 wrote 0xf0f, waking empty txq2/3 too),
 * when the engine is idle or busy on another queue (pd_ul+0x88 bits 12-13 = the queue being served + 1).
 */
static unsigned long long dp_arb_other;

static int
dp_arb_rearm_idle(void)
{
	uint32_t a = DPR(dp_ao_ul, 0x1c), set = 0;
	int r = 0;

	for (uint32_t q = 0; q < (dp_ack_q ? 2u : 1u); q++) {
		uint32_t m = (1u << q) | (1u << (q + 8));
		uint32_t st;
		int i;

		if ((a & m) == m) {
			continue;
		}
		st = DPR(dp_pd_ul, 0x88);
		if (dp_arb_idle) {
			for (i = 0; i < 2000 && !(st & (1u << 11)) && ((st >> 12) & 3u) == q + 1; i++) {
				st = DPR(dp_pd_ul, 0x88);
			}
			if (i) {
				dp_arb_idle_wait++;
			}
			if (!(st & (1u << 11)) && ((st >> 12) & 3u) == q + 1) {
				dp_arb_busy++;
				r = -1;
				continue;
			}
			if (!(st & (1u << 11))) {
				dp_arb_other++;
			}
		}
		set |= m;
	}
	if (set) {
		dp_arb_rearm++;
		DPW(dp_ao_ul, 0x1c, DPR(dp_ao_ul, 0x1c) | set);
		return 1;
	}
	return r;
}

static bool
lapis_dp_transmit(__unused uint8_t mux, const void *packet, size_t length)
{
	volatile uint32_t *drb;
	uint32_t i0, i1, slot, words = 4;
	uint32_t n = (uint32_t)length;
	const uint8_t *p = packet;

	if (!dp_on || !dp_cell) {
		return false;   /* k336: DPMAIF down (a modem restart) */
	}
	/*
	 * k323: Android's ccmni sends TCP ACKs (no payload) on their own txq (NET_ACK_TXQ_INDEX: txq1 after the LHIF
	 * remap; its live dump shows txq0 and txq1 both busy, 2048 DRBs each); we sent everything on txq0. ACKs on txq1
	 * now, each txq with its own write index. lapisdp_ackq=0: all on txq0 (k322).
	 */
	{
		uint32_t want = 0;

		if (dp_ack_q && length >= 40 && (p[0] >> 4) == 4 && p[9] == 6) {
			uint32_t ihl = (uint32_t)(p[0] & 0xf) * 4, ipl = (uint32_t)p[2] << 8 | p[3];

			if (ihl >= 20 && length >= ihl + 20) {
				uint32_t thl = (uint32_t)(p[ihl + 12] >> 4) * 4;

				if (ipl == ihl + thl && (p[ihl + 13] & 0x10) && !(p[ihl + 13] & 0x07)) {
					want = 1;       /* ACK flag, no SYN/FIN/RST, no payload */
				}
			}
		}
		if (want != dp_txq) {
			dp_wr_q[dp_txq] = dp_drb_wr;
			dp_txq = want;
			dp_drb_wr = dp_wr_q[want];
		}
		if (want) {
			dp_ack_sent++;
		}
	}
	drb = (volatile uint32_t *)(dp_mem + DP_DRB_OFF + DP_DRB_STRIDE * dp_txq);
	i0 = dp_drb_wr;
	i1 = (dp_drb_wr + 1) % DP_DRB_N;
	slot = DP_TXQ_SLOTS() + 2048u * ((i0 / 2) % DP_TX_SLOTS);

	if (dp_txq_move) {
		dp_txq_next(dp_txq_move);
		dp_txq_move = 0;
		drb = (volatile uint32_t *)(dp_mem + DP_DRB_OFF + DP_DRB_STRIDE * dp_txq);
		i0 = dp_drb_wr;
		i1 = (dp_drb_wr + 1) % DP_DRB_N;
		slot = DP_TXQ_SLOTS() + 2048u * ((i0 / 2) % DP_TX_SLOTS);
	}

	/*
	 * k289: the IP packet's own length, not the frame's: the stack pads short Ethernet frames to 60 bytes (a 40-byte
	 * TCP ACK went with 6 bytes of padding), and the modem's UL engine read packet_len against the IP header.
	 */
	if (n >= 20 && (p[0] >> 4) == 4) {
		uint32_t ipl = (uint32_t)p[2] << 8 | p[3];

		if (ipl >= 20 && ipl < n) {
			dp_cell_trim++;
			n = ipl;
		}
	} else if (n >= 40 && (p[0] >> 4) == 6) {
		uint32_t ipl = 40 + ((uint32_t)p[4] << 8 | p[5]);

		if (ipl < n) {
			dp_cell_trim++;
			n = ipl;
		}
	}
	/*
	 * k375: k374 RESULT: VoLTE REGISTERED (+CIREG: 2,1,5; IMS_PDN / IMS_REG / SIP indications), the calls are IMS
	 * (+CLCC mode 20) and their audio works; data in the call was held by k295's rule below (182 packets held). That
	 * rule was for circuit calls before the k348 UL fix: with VoLTE registered data goes on in a call.
	 */
	if (lapis_call_audio && ims_reg != 1) {
		/* k295: k294 (no data) carried the voice up, k292/k293 (data, UL stalled) did not: no data sends in a call */
		if (!dp_call_said) {
			dp_call_said = 1;
			printf("LAPIS DPMAIF: a call: data sends held until it ends (UL ch0 %#x)\n", DPR(dp_ul_sram, 0xe0 + 4 * dp_txq));
		}
		dp_call_drops++;
		return false;
	}
	if (dp_call_said) {
		dp_call_said = 0;
		printf("LAPIS DPMAIF: the call ended: data sends again (%u held)\n", dp_call_drops);
	}
	if (!dp_on || n == 0 || n > 2048 || (!dp_ul_reset && (DPR(dp_ul_sram, 0xe0 + 4 * dp_txq) & 0xffff) + 8 > DP_TX_INFLIGHT)) {
		dp_cell_tx_drop++;
		return false;
	}
	for (uint32_t k = 0; k < n; k++) {
		dp_mem[slot + k] = p[k];
	}
	/*
	 * k292: k284-k291 wrote, before each send, the IP busy, its mask, CG_EN and the txqs' arbitration (ARB0 |= 0xf0f),
	 * and acknowledged all status. Android sets those once at start and only acknowledges in its interrupt; ARB0 reads
	 * 0 on Android while data flows (the modem clears it). The UL stalls (k287, k288, k291) came under load, k291's
	 * at a 5G -> LTE change: sends now as Android's (DRBs, the add, then the add's not-ready waited out); the old
	 * writes only after a stall (dp_tx_kicks, set by the stall watchdog).
	 */
	if (dp_ul_reset) {
		dp_ul_reset = 0;
		dp_ul_reinit();
		if ((DPR(dp_ul_sram, 0xe0 + 4 * dp_txq) & 0xffff) + 8 > DP_TX_INFLIGHT) {
			dp_cell_tx_drop++;
			return false;
		}
		i0 = dp_drb_wr;
		i1 = (dp_drb_wr + 1) % DP_DRB_N;
		slot = DP_TXQ_SLOTS() + 2048u * ((i0 / 2) % DP_TX_SLOTS);
		for (uint32_t k = 0; k < n; k++) {
			dp_mem[slot + k] = p[k];
		}
	}
	if (dp_tx_kicks) {
		/*
		 * k315: which of k292's six per-send writes are needed, one bit each (lapisdp_kick): 1 ARB0 |= 0xf0f, 2 AP IP
		 * busy clear, 4 IP busy mask 0, 8 CG_EN, 16 UL status ack, 32 DL status ack. Android writes ARB0 once at the
		 * txq's start and never again; we re-set it at every send while the modem keeps clearing it (it reads 0 in
		 * every log): forcing the UL on while the modem has stopped it may be what wedges the engine (k287-k314
		 * stalls, under load, at 5G<->LTE changes). Default: all but ARB0.
		 */
		if (dp_kick_mask & 2) {
			DPW(dp_pd_misc, 0x60, 0xffffffffu);
		}
		if (dp_kick_mask & 4) {
			DPW(dp_ao_ul, 0x9c, 0);
		}
		if (dp_kick_mask & 8) {
			DPW(dp_pd_misc, 0x68, 0x7f);
		}
		if (dp_kick_mask & 1) {
			/* k317: only when the queue was stopped (counted); k324: and only with the engine idle */
			(void)dp_arb_rearm_idle();
		}
		if (dp_kick_mask & 16) {
			/*
			 * k327: Android's drv3_isr0 acknowledges only the UL status bits that are NOT masked
			 * (L2TISAR0 &= ~L2TIMR0); k292-k326 wrote all ones before every send, clearing the masked MD not
			 * ready / power not ready / empty bits the engine may still be using. lapisdp_ackall=1: k326.
			 */
			if (dp_ack_all) {
				DPW(dp_pd_misc, 0x00, 0xffffffffu);
			} else {
				uint32_t st = DPR(dp_pd_misc, 0x00) & ~DPR(dp_ao_ul, 0x80);

				if (st) {
					DPW(dp_pd_misc, 0x00, st);
				}
			}
		}
		if (dp_kick_mask & 32) {
			DPW(dp_pd_misc, 0x50, 0xffffffffu);     /* DL status: unchanged (one change at a time) */
		}
	} else if (DPR(dp_pd_misc, 0x60)) {
		DPW(dp_pd_misc, 0x60, DPR(dp_pd_misc, 0x60));   /* Android's ccci_drv_clear_ip_busy() */
	}
	if (dp_arb1) {
		/*
		 * k329: Android live (data working): pd_ul+0x14 NRL2_DPMAIF_UL_CHNL_ARB1 = 0x3f00 (channels 0-5 arbitration);
		 * ours read 0 the whole time (k328 dumps). Set as Android's before a send when it is not (counted).
		 */
		uint32_t a1 = DPR(dp_pd_ul, 0x14);

		if ((a1 & 0x3f00u) != 0x3f00u) {
			if (dp_arb1_set < 4) {
				printf("LAPIS DPMAIF: k329: UL_CHNL_ARB1 %#x -> |0x3f00 (send %llu)\n", a1, dp_cell_tx);
			}
			dp_arb1_set++;
			DPW(dp_pd_ul, 0x14, a1 | 0x3f00u);
		}
	}
	/*
	 * k330: since k323 10 of 12 stalls stopped on a packet whose msg DRB sits 16 bytes into a 32-byte block (DRB
	 * index = 2 mod 4): the engine may fetch DRBs 32 bytes at a time and catch a block whose second half we had
	 * not written yet. A packet now fills a whole 32-byte block: msg DRB + 3 payload DRBs (the packet in 3 pieces,
	 * as Android's scatter-gather frags). When our index is not on a block start (after a re-init) the packet goes
	 * as before (2 DRBs) and the next one is on a block. lapisdp_blk4=0: k329.
	 */
	if (dp_blk4 && i0 % 4 == 0 && n >= 24) {
		uint32_t i2 = (i0 + 2) % DP_DRB_N, i3 = (i0 + 3) % DP_DRB_N, pa = n / 3, pb = n / 3, pc = n - pa - pb;

		drb[2 * i0] = 1u | (1u << 2) | (n << 16);
		drb[2 * i0 + 1] = (uint32_t)dp_ccmni << 16;
		drb[2 * i1] = (1u << 2) | (DP_EXT(DP_PA) << 8) | (pa << 16);
		drb[2 * i1 + 1] = (uint32_t)(DP_PA + slot);
		drb[2 * i2] = (1u << 2) | (DP_EXT(DP_PA) << 8) | (pb << 16);
		drb[2 * i2 + 1] = (uint32_t)(DP_PA + slot + pa);
		drb[2 * i3] = (DP_EXT(DP_PA) << 8) | (pc << 16);
		drb[2 * i3 + 1] = (uint32_t)(DP_PA + slot + pa + pb);
		__asm__ volatile ("dsb sy" ::: "memory");
		dp_drb_wr = (i3 + 1) % DP_DRB_N;
		words = 8;
		dp_blk4_n++;
	} else {
		drb[2 * i0] = 1u | (1u << 2) | (n << 16);
		drb[2 * i0 + 1] = (uint32_t)dp_ccmni << 16;
		drb[2 * i1] = (DP_EXT(DP_PA) << 8) | (n << 16);
		drb[2 * i1 + 1] = (uint32_t)(DP_PA + slot);
		__asm__ volatile ("dsb sy" ::: "memory");
		dp_drb_wr = (i1 + 1) % DP_DRB_N;
	}
	if (dp_wait_clear(dp_pd_ul, 0xb0 + 4 * dp_txq, 1u << 31, "DRB add")) {
		dp_cell_tx_drop++;
		return false;
	}
	DPW(dp_pd_ul, 0xb0 + 4 * dp_txq, words | (1u << 31));
	(void)dp_wait_clear(dp_pd_ul, 0xb0 + 4 * dp_txq, 1u << 31, "DRB add (after)");
	dp_cell_tx++;
	return true;
}


/*
 * k298: Android's drv3_hw_reset_v1 (dpmaif node hw-reset-ver 1, mt6878 = the "other" platforms): infra_ao 0x208
 * bit 15 off, infracfg 0x1020e000 + 0xF50 bit 22 (PD reset), infra_ao 0x130 bit 0 (AO reset), 0x134 bit 0 (AO
 * clear), 0xF54 bit 22 (PD clear), each 500 us apart; then our dp_start again (rings, BAT, txqs, init done).
 * Android does it only with the modem stopped (and force-asserts the modem when a txq stays blocked): here with the
 * modem up. All four DPMAIF pages are kept before and compared after, to see what the modem had written.
 */
static uint32_t dp_snap[2][4][1024];
static const uint64_t dp_snap_pa[4] = { 0x10014000, 0x1022c000, 0x1022d000, 0x1022e000 };
static unsigned dp_hw_resets, dp_reset_at_stall;
/* k301: k300's reset brought data back (713 KB/s) and the modem asserted at once (lhif_dev_data.c 1519): off;
 * lapisdp_reset=N allows N */
static unsigned dp_hw_reset_max;

static void
dp_snapshot(int k)
{
	for (int b = 0; b < 4; b++) {
		volatile uint32_t *r = reg_map(dp_snap_pa[b]);

		for (int i = 0; i < 1024; i++) {
			dp_snap[k][b][i] = r[i];
		}
	}
}

static void
dp_hw_reset(void)
{
	volatile uint32_t *ifr = reg_map(0x10001000), *icfg = reg_map(0x1020e000);
	unsigned said = 0, diffs = 0;
	uint32_t dbg;
	int i;

	dp_hw_resets++;
	printf("LAPIS DPMAIF: k298: UL engine stuck (UL ch%u %#x, UL dbg %#x): hardware reset %u and start again\n", dp_txq,
	    DPR(dp_ul_sram, 0xe0 + 4 * dp_txq), DPR(dp_pd_ul, 0x88), dp_hw_resets);
	dp_on = 0;
	delay(3000);                    /* a send in progress ends */
	dp_snapshot(0);
	DPW(dp_ao_ul, 0x1c, DPR(dp_ao_ul, 0x1c) & ~0xf0fu);
	for (i = 0; i < 1000 && !((dbg = DPR(dp_pd_ul, 0x88)) & (1u << 11)); i++) {
		delay(100);
	}
	printf("LAPIS DPMAIF: k298: arbitration off: UL %s after %d00 us (dbg %#x)\n", (dbg & (1u << 11)) ? "idle" : "NOT idle", i, dbg);
	ifr[0x208 / 4] &= ~(1u << 15);
	delay(500);
	icfg[0xf50 / 4] = 1u << 22;
	delay(500);
	ifr[0x130 / 4] = 1u;
	delay(500);
	ifr[0x134 / 4] = 1u;
	delay(500);
	icfg[0xf54 / 4] = 1u << 22;
	delay(500);
	printf("LAPIS DPMAIF: k298: reset done: infra_ao+0x208 %#x, UL ch0 %#x, PIT wr %u\n", ifr[0x208 / 4],
	    DPR(dp_ul_sram, 0xe0), DPR(dp_dl_sram, 0x60) & 0x3ffff);
	dp_pit_rd = 0;
	dp_pit_seq = 0;
	dp_drb_wr = 0;
	dp_txq = 0;
	dp_start();
	dp_snapshot(1);
	for (int b = 0; b < 4; b++) {
		for (i = 0; i < 1024; i++) {
			if (dp_snap[0][b][i] != dp_snap[1][b][i]) {
				diffs++;
				if (said++ < 120) {
					printf("LAPIS DPMAIF: k298: %#llx: %#x -> %#x\n", dp_snap_pa[b] + 4u * i, dp_snap[0][b][i], dp_snap[1][b][i]);
				}
			}
		}
	}
	printf("LAPIS DPMAIF: k298: after the restart: %s, %u words differ; UL ch0 %#x, ARB0 %#x, UL L2 %#x\n",
	    dp_on ? "running" : "NOT running", diffs, DPR(dp_ul_sram, 0xe0), DPR(dp_ao_ul, 0x1c), DPR(dp_pd_misc, 0x00));
}

/*
 * k331: read-only DVFSRC probe (0x1c00f000, the DRAM/vcore level arbiter). Android's ccci votes DRAM bandwidth up
 * (icc-mdspd-bw -> dvfsrc opp0/opp1) while data is fast; under iOS nobody votes, so the DRAM level may hop during
 * traffic. Every 50 ms the first 1 KB is read and changes are kept (ring of 48, counts per word); the 10 s line
 * says the words that changed, each stall the changes of the last 3 s. lapisdp_dvfsrc=0: off.
 */
static int dp_dvfsrc = 1;
static volatile uint32_t *dp_dvr;
static uint32_t dp_dv_snap[256], dp_dv_cnt[256];
static struct { uint64_t ms; uint16_t off; uint32_t was, now; } dp_dv_ring[48];
static unsigned dp_dv_ri, dp_dv_seen;

static void
dp_dvfsrc_sample(uint64_t now_ns)
{
	static uint64_t next;

	if (!dp_dvfsrc || now_ns < next) {
		return;
	}
	next = now_ns + 50000000ULL;
	if (dp_dvr == NULL) {
		dp_dvr = reg_map(0x1c00f000);
		for (int i = 0; i < 256; i++) {
			dp_dv_snap[i] = dp_dvr[i];
		}
		printf("LAPIS DVFSRC: k331: first read: +0 %08x %08x %08x %08x, +0x10 %08x %08x %08x %08x\n", dp_dv_snap[0],
		    dp_dv_snap[1], dp_dv_snap[2], dp_dv_snap[3], dp_dv_snap[4], dp_dv_snap[5], dp_dv_snap[6], dp_dv_snap[7]);
		return;
	}
	for (int i = 0; i < 256; i++) {
		uint32_t v = dp_dvr[i];

		if (v != dp_dv_snap[i]) {
			dp_dv_ring[dp_dv_ri % 48].ms = now_ns / 1000000ULL;
			dp_dv_ring[dp_dv_ri % 48].off = (uint16_t)(4 * i);
			dp_dv_ring[dp_dv_ri % 48].was = dp_dv_snap[i];
			dp_dv_ring[dp_dv_ri % 48].now = v;
			dp_dv_ri++;
			dp_dv_cnt[i]++;
			dp_dv_snap[i] = v;
		}
	}
}

static void
dp_dvfsrc_say(uint64_t now_ns, int at_stall)
{
	char b[400];
	int o = 0;

	if (!dp_dvfsrc || dp_dvr == NULL) {
		return;
	}
	if (!at_stall) {
		for (int i = 0; i < 256 && o < 340; i++) {
			if (dp_dv_cnt[i]) {
				o += snprintf(b + o, sizeof(b) - o, " +%x:%u=%x", 4 * i, dp_dv_cnt[i], dp_dv_snap[i]);
			}
		}
		b[o] = 0;
		printf("LAPIS DVFSRC: changed words (count=now):%s\n", o ? b : " none");
		return;
	}
	printf("LAPIS DVFSRC: at the stall, changes in the last 3 s (%u kept):\n", dp_dv_ri);
	for (unsigned k = dp_dv_ri > 48 ? dp_dv_ri - 48 : 0; k < dp_dv_ri; k++) {
		uint64_t ms = dp_dv_ring[k % 48].ms;

		if (ms + 3000 >= now_ns / 1000000ULL) {
			printf("LAPIS DVFSRC:   -%llu ms +%x %08x -> %08x\n", now_ns / 1000000ULL - ms, dp_dv_ring[k % 48].off,
			    dp_dv_ring[k % 48].was, dp_dv_ring[k % 48].now);
		}
	}
}

/*
 * k335: Android's live dump (data working) has values in AO MISC SRAM (pd_ul+0xe00) +0x00/+0x04/+0x30/+0x34 and AO UL
 * SRAM (pd_ul+0xd00) +0x90..+0xfc (counters / read indexes the modem or the hardware keeps); ours were never read
 * while data runs. Read-only, said every 10 s and at stalls 1-2, with the MD-side regions next to them.
 */
static void
dp_md_side(const char *when)
{
	volatile uint32_t *ms = dp_misc_sram, *us = dp_ul_sram;

	printf("LAPIS DPMAIF: k335 %s: misc_sram +0 %08x %08x %08x +30 %08x %08x %08x %08x; ul_sram +80 %08x %08x %08x %08x "
	    "+90 %08x %08x %08x %08x +a0 %08x %08x %08x %08x\n", when, ms[0], ms[1], ms[2], ms[12], ms[13], ms[14], ms[15],
	    us[32], us[33], us[34], us[35], us[36], us[37], us[38], us[39], us[40], us[41], us[42], us[43]);
	printf("LAPIS DPMAIF: k335 %s: ul_sram +b0 %08x %08x %08x %08x +c0 %08x %08x %08x %08x +d0 %08x %08x %08x %08x "
	    "+e0 %08x %08x %08x %08x +f0 %08x %08x %08x %08x\n", when, us[44], us[45], us[46], us[47], us[48], us[49],
	    us[50], us[51], us[52], us[53], us[54], us[55], us[56], us[57], us[58], us[59], us[60], us[61], us[62], us[63]);
}

/*
 * k339: the same register ranges as Android's drv3_dump_register (echo dpmaif > /sys/kernel/ccci/mdsys/dump), read-only,
 * same offsets, so the two can be compared word by word: under load (10 s blocks with >= 1000 RX, at most 4) and at
 * stalls 1-2 BEFORE any kick. pd_sram (Android writes CG_EN to read it) left out.
 */
static void
dp_and_range(const char *when, const char *name, volatile uint32_t *b, uint32_t len)
{
	for (uint32_t o = 0; o < len; o += 16) {
		printf("LAPIS DPDUMP %s %s +%03x: %08x %08x %08x %08x\n", when, name, o, b[o / 4],
		    o + 4 < len ? b[o / 4 + 1] : 0, o + 8 < len ? b[o / 4 + 2] : 0, o + 12 < len ? b[o / 4 + 3] : 0);
	}
}

/*
 * k342: read only: every non-zero word of DVFSRC (0x1c00f000, 4 KB) and SPM (0x1c001000, 4 KB), the two blocks
 * Android's dvfsrc_dump reads. Android (2026-12-15): CONTROL 0x652e02ab, CURRENT/TARGET 2, SW_BW 47/98, SPM PC 0x2df6,
 * SPM DVFS CMD0 0x144f0059...; k331 saw DVFSRC +0 = 8 and the rest of the first 1 KB 0 under iOS: is DVFSRC (and
 * the SPM firmware that runs DRAM DVFS) set up at all under iOS? Said at the first 10 s line, load1 and stall1.
 * lapisdp_dvfsfull=0: off.
 */
static int dp_dvfs_full = 1;

static void
dp_dvfs_block(const char *when, const char *name, uint64_t pa)
{
	volatile uint32_t *b = (volatile uint32_t *)ml_io_map(pa, 0x1000);
	char line[200];
	int o = 0, n = 0;

	for (uint32_t i = 0; i < 0x400; i++) {
		uint32_t v = b[i];

		if (v == 0) {
			continue;
		}
		n++;
		o += snprintf(line + o, sizeof(line) - (size_t)o, " %03x:%08x", 4 * i, v);
		if (o > 150) {
			printf("LAPIS DVFSDUMP %s %s:%s\n", when, name, line);
			o = 0;
		}
	}
	printf("LAPIS DVFSDUMP %s %s:%s (%d non-zero words)\n", when, name, o ? line : "", n);
}

static void
dp_dvfs_dump(const char *when)
{
	if (!dp_dvfs_full) {
		return;
	}
	dp_dvfs_block(when, "dvfsrc", 0x1c00f000ULL);
	dp_dvfs_block(when, "spm", 0x1c001000ULL);
}

/*
 * k343: DVFSRC started as Android does. k342: under iOS DVFSRC is off (+0 = 8; Android's CONTROL 0x652e02ab), its
 * level history frozen from boot, so the DRAM stays at one level and nobody serves bandwidth requests (the modem's
 * MD_HRT/MD_SCEN too). Android: mtk_dvfsrc's probe asks ATF MTK_SIP_VCOREFS_CONTROL (0xc2000506) cmd 0 (INIT, as
 * upstream Linux mtk-dvfsrc.c), then mtk-dvfsrc-start.ko ("Vcore DVFS Enable") cmd 1 (START, free run); nothing
 * else (disassembled from the phone's module). Here the same two calls once, before the modem is powered, with the
 * DVFSRC/SPM dumps before and after. lapisdvfsrc=0: not started (k342).
 */
static uint64_t
dvfsrc_smc(uint64_t cmd)
{
	register uint64_t x0 __asm__("x0") = 0xc2000506ULL;
	register uint64_t x1 __asm__("x1") = cmd;
	register uint64_t x2 __asm__("x2") = 0;
	register uint64_t x3 __asm__("x3") = 0;
	register uint64_t x4 __asm__("x4") = 0;
	register uint64_t x5 __asm__("x5") = 0;
	register uint64_t x6 __asm__("x6") = 0;
	register uint64_t x7 __asm__("x7") = 0;
	__asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3),
	    "+r"(x4), "+r"(x5), "+r"(x6), "+r"(x7) : :
	    "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
	return x0;
}

static void
dvfsrc_start_as_android(void)
{
	static int done;
	int on = 0;     /* k343 result: DVFSRC came up (CONTROL 0x652e02ab) but the stall stayed and the screen flickered
			 * grey (nobody votes display bandwidth under iOS): off; lapisdvfsrc=1 starts it */
	uint64_t r0, r1;

	(void)PE_parse_boot_argn("lapisdvfsrc", &on, sizeof(on));
	if (done || !on) {
		return;
	}
	done = 1;
	dp_dvfs_dump("before_start");
	r0 = dvfsrc_smc(0);
	delay_for_interval(10, NSEC_PER_MSEC);
	r1 = dvfsrc_smc(1);
	delay_for_interval(100, NSEC_PER_MSEC);
	printf("LAPIS DVFSRC: k343: ATF VCOREFS INIT -> %#llx, START -> %#llx; +0 now %#x\n", r0, r1,
	    *(volatile uint32_t *)ml_io_map(0x1c00f000ULL, 0x1000));
	dp_dvfs_dump("after_start");
}

static void
dp_android_dump(const char *when)
{
	if (strcmp(when, "load1") == 0 || strcmp(when, "stall1") == 0) {
		dp_dvfs_dump(when);
	}
	dp_and_range(when, "pd_ul", dp_pd_ul, 180);
	dp_and_range(when, "ao_ul_e0", dp_ao_ul + 0xe0 / 4, 16);
	dp_and_range(when, "pd_dl", dp_pd_dl, 68);
	dp_and_range(when, "pd_dl_80", dp_pd_dl + 0x80 / 4, 128);
	dp_and_range(when, "dma_rd", dp_pd_ul + 0x200 / 4, 200);
	dp_and_range(when, "dma_wr", dp_pd_ul + 0x300 / 4, 92);
	dp_and_range(when, "ao_dl", dp_ao_dl, 124);
	dp_and_range(when, "pd_misc", dp_pd_misc, 112);
	dp_and_range(when, "misc_sram", dp_misc_sram, 256);
	dp_and_range(when, "ul_sram", dp_ul_sram, 256);
	dp_and_range(when, "dl_sram", dp_dl_sram, 256);
	printf("LAPIS DPDUMP %s end: ao_ul 0x1c %08x 0x80 %08x 0x90 %08x 0x9c %08x pd_ul 0x14 %08x; TX %llu RX %llu\n", when,
	    DPR(dp_ao_ul, 0x1c), DPR(dp_ao_ul, 0x80), DPR(dp_ao_ul, 0x90), DPR(dp_ao_ul, 0x9c), DPR(dp_pd_ul, 0x14),
	    dp_cell_tx, dp_cell_rx);
}

static unsigned
lapis_dp_rx(void (*receive)(uint8_t mux, const uint8_t *packet, size_t length))
{
	static uint32_t ch = 0xff;
	static uint8_t buf[2048];
	uint32_t wr, nb = 0, nf = 0, cnt = 0, got = 0;

	if (!dp_on || !dp_cell) {
		return 0;
	}
	{
		uint64_t dvn;

		absolutetime_to_nanoseconds(mach_absolute_time(), &dvn);
		dp_dvfsrc_sample(dvn);
		{
			/*
			 * k340: k329-k339: UL_CHNL_ARB1 (pd_ul+0x14) low bits (txq0/txq1) go 0x3f00 -> 0x3f03 exactly at every
			 * stall and stay; a few times one bit came and went before (k329 0x3f01, k330 0x3f02). Android: 0x3f00.
			 * Every change said (at most 60), with the UL state.
			 */
			static uint32_t a1_last = ~0u;
			static unsigned a1_said;
			uint32_t a1 = DPR(dp_pd_ul, 0x14);

			if ((a1 & 0x3fu) != (a1_last & 0x3fu) && a1_last != ~0u && a1_said < 60) {
				a1_said++;
				printf("LAPIS DPMAIF: k340: ARB1 %#x -> %#x at %llu ms; UL ch0 %#x ch1 %#x, STA2 %#x STA3 %#x, UL L2 %#x, ARB0 %#x; TX %llu RX %llu\n",
				    a1_last, a1, dvn / 1000000ULL, DPR(dp_ul_sram, 0xe0), DPR(dp_ul_sram, 0xe4), DPR(dp_pd_ul, 0x88),
				    DPR(dp_pd_ul, 0x8c), DPR(dp_pd_misc, 0x00), DPR(dp_ao_ul, 0x1c), dp_cell_tx, dp_cell_rx);
			}
			a1_last = a1;
		}
		if (dp_isr) {
			/*
			 * k333: Android's drv3_isr0 UL part, run from the poll (we have no DPMAIF interrupt): IP busy cleared;
			 * status & ~mask acknowledged; a queue done -> that queue's done masked and unmasked 0.5 ms later
			 * (drv3_irq_tx_done + txq_done_timer), MD_PWR_NOTRDY unmasked again; else MD_PWR_NOTRDY -> masked.
			 * k292-k332 acked all ones before each send and kept MD_PWR_NOTRDY masked (k317). lapisdp_isr=0: k332.
			 */
			static uint64_t unmask_at;
			static uint32_t masked_done;
			uint32_t ipb = DPR(dp_pd_misc, 0x60), mr = DPR(dp_ao_ul, 0x80), st;

			if (ipb) {
				DPW(dp_pd_misc, 0x60, ipb);
			}
			if (masked_done && dvn >= unmask_at) {
				DPW(dp_ao_ul, 0x84, masked_done);
				masked_done = 0;
			}
			st = DPR(dp_pd_misc, 0x00) & ~mr;
			if (st) {
				DPW(dp_pd_misc, 0x00, st);
				if (st & 0xfu) {
					DPW(dp_ao_ul, 0x88, st & 0xfu);
					masked_done |= st & 0xfu;
					unmask_at = dvn + 500000ULL;
					dp_isr_done++;
					if (mr & (0x1fu << 15)) {
						DPW(dp_ao_ul, 0x84, 0x1fu << 15);
					}
				} else if (st & (0x1fu << 15)) {
					DPW(dp_ao_ul, 0x88, 0x1fu << 15);
					dp_isr_pwr++;
				}
				if (st & (0x1fu << 20)) {
					dp_isr_err++;
				}
			}
		}
	}
	/*
	 * k288: k287's UL stopped after ~13000 packets with the ring full (UL ch0 0xf001f8: read index 240 words, 504
	 * waiting) and never moved again. Watch it: unchanged with packets waiting for ~1 s of polls -> say the UL
	 * state once per stall and kick it (status acknowledged, IP busy unmasked, CG_EN, arbitration, AP IP busy clear).
	 */
	/* k324: a queue stopped with packets waiting and no send coming: re-armed here too, engine idle only */
	if (dp_arb_idle && dp_tx_kicks && (dp_kick_mask & 1) &&
	    ((DPR(dp_ul_sram, 0xe0) & 0xffff) != 0 || (DPR(dp_ul_sram, 0xe4) & 0xffff) != 0)) {
		(void)dp_arb_rearm_idle();
	}
	/* k323: watched per txq (txq1 carries the TCP ACKs) */
	for (uint32_t wq = 0; wq < (dp_ack_q ? 2u : 1u); wq++)
	{
		static uint32_t lastq[2], sameq[2], stalls;
		uint32_t ul = DPR(dp_ul_sram, 0xe0 + 4 * wq);

		if ((ul & 0xffff) != 0 && ul == lastq[wq]) {
			if (++sameq[wq] == 400) {
				stalls++;
				if (stalls <= 2) {
					dp_android_dump(stalls == 1 ? "stall1" : "stall2");
				}
				if (stalls == 3 && md_ee_assert && md_ee_want == 0) {
					md_ee_want = 1;         /* k344: the main loop sends it */
					printf("LAPIS DPMAIF: k344: stall 3 (kicks did not clear it): forced modem assert requested; UL dbg %#x %#x\n",
					    DPR(dp_pd_ul, 0x88), DPR(dp_pd_ul, 0x8c));
				}
				if (dp_arb1_clear && (DPR(dp_pd_ul, 0x14) & 0x3fu) && stalls <= 24) {
					/* k340: plain write without the low bits, then (if they stay) the same value back (write-1-clear?) */
					uint32_t a0 = DPR(dp_pd_ul, 0x14), a1, a2, r0 = DPR(dp_ul_sram, 0xe0 + 4 * wq), r1, r2;

					DPW(dp_pd_ul, 0x14, a0 & ~0x3fu);
					delay(1000);
					a1 = DPR(dp_pd_ul, 0x14);
					r1 = DPR(dp_ul_sram, 0xe0 + 4 * wq);
					if (a1 & 0x3fu) {
						DPW(dp_pd_ul, 0x14, a1);
						delay(1000);
					}
					a2 = DPR(dp_pd_ul, 0x14);
					delay(5000);
					r2 = DPR(dp_ul_sram, 0xe0 + 4 * wq);
					printf("LAPIS DPMAIF: k340: stall %u: ARB1 %#x -> write %#x -> %#x -> %#x; txq%u %#x -> %#x -> %#x 6 ms later; STA2 %#x\n",
					    stalls, a0, a0 & ~0x3fu, a1, a2, wq, r0, r1, r2, DPR(dp_pd_ul, 0x88));
				}
				if (stalls <= 24) {
					printf("LAPIS DPMAIF: UL stall %u on txq%u: UL ch %#x, UL L2 %#x, DL L2 %#x, ARB0 %#x, CG_EN %#x, "
					    "IP busy mask %#x, AP IP busy %#x, infra_ao+0xc00 %#x, UL dbg %#x %#x %#x; TX %llu RX %llu: kicked\n",
					    stalls, wq, ul, DPR(dp_pd_misc, 0x00), DPR(dp_pd_misc, 0x50), DPR(dp_ao_ul, 0x1c), DPR(dp_pd_misc, 0x68),
					    DPR(dp_ao_ul, 0x9c), DPR(dp_pd_misc, 0x60), dp_ifr ? dp_ifr[0xc00 / 4] : 0,
					    DPR(dp_pd_ul, 0x88), DPR(dp_pd_ul, 0x8c), DPR(dp_pd_ul, 0x90), dp_cell_tx, dp_cell_rx);
				}
				if (stalls <= 2) {
					dp_md_side("stall");
				}
				if (stalls <= 3) {
					uint64_t dvn;

					absolutetime_to_nanoseconds(mach_absolute_time(), &dvn);
					dp_dvfsrc_say(dvn, 1);
				}
				if (stalls <= 24) {
					volatile uint32_t *d = (volatile uint32_t *)(dp_mem + DP_DRB_OFF + DP_DRB_STRIDE * wq);
					uint32_t k = ((ul >> 16) / 2) % DP_DRB_N, sl = (DP_TXS_OFF + ((wq & 1) ? 0x40000u : 0u)) + 2048u * ((k / 2) % DP_TX_SLOTS);

					printf("LAPIS DPMAIF: stuck at DRB %u: %08x %08x | %08x %08x; IP v%u len %u proto %u frag %#x\n", k,
					    d[2 * k], d[2 * k + 1], d[2 * ((k + 1) % DP_DRB_N)], d[2 * ((k + 1) % DP_DRB_N) + 1],
					    dp_mem[sl] >> 4, (uint32_t)dp_mem[sl + 2] << 8 | dp_mem[sl + 3], dp_mem[sl + 9],
					    (uint32_t)dp_mem[sl + 6] << 8 | dp_mem[sl + 7]);
				}
				if (!dp_tx_kicks) {
					dp_tx_kicks = 1;
					printf("LAPIS DPMAIF: k292: UL stall: back to k291's writes before each send\n");
				}
				dp_ul_reset = dp_ul_reinit_on;	/* k295: off (k293's re-init never reset the engine) */
				DPW(dp_pd_misc, 0x00, 0xffffffffu);
				DPW(dp_pd_misc, 0x50, 0xffffffffu);
				DPW(dp_pd_misc, 0x60, 0xffffffffu);
				DPW(dp_ao_ul, 0x9c, 0);
				DPW(dp_pd_misc, 0x68, 0x7f);
				{
					/* k326: does it stay on? ARB0 before, right after, and ~1 ms after the re-arm */
					uint32_t b0 = DPR(dp_ao_ul, 0x1c), b1, b2;

					DPW(dp_ao_ul, 0x1c, b0 | 0x303u);
					b1 = DPR(dp_ao_ul, 0x1c);
					delay(1000);
					b2 = DPR(dp_ao_ul, 0x1c);
					if (stalls <= 24) {
						printf("LAPIS DPMAIF: k326: ARB0 %#x -> %#x, 1 ms later %#x; UL status %#x, UL dbg %#x %#x\n",
						    b0, b1, b2, DPR(dp_pd_misc, 0x00), DPR(dp_pd_ul, 0x88), DPR(dp_pd_ul, 0x90));
					}
				}
				if (dp_pwr_mask) {
					DPW(dp_ao_ul, 0x88, 0x1fu << 15);
				}
				if (stalls <= 24 && dp_ifr) {
					printf("LAPIS DPMAIF: k318: at the stall CG2 %#x CG3 %#x CG4 %#x; UL dbg 0x80-0xa4: %#x %#x %#x %#x %#x %#x %#x %#x %#x %#x\n",
					    dp_ifr[0xac / 4], dp_ifr[0xc8 / 4], dp_ifr[0xe8 / 4], DPR(dp_pd_ul, 0x80), DPR(dp_pd_ul, 0x84),
					    DPR(dp_pd_ul, 0x88), DPR(dp_pd_ul, 0x8c), DPR(dp_pd_ul, 0x90), DPR(dp_pd_ul, 0x94), DPR(dp_pd_ul, 0x98),
					    DPR(dp_pd_ul, 0x9c), DPR(dp_pd_ul, 0xa0), DPR(dp_pd_ul, 0xa4));
				}
				if (!md_restart_want && md_restarts < md_restart_max && stalls - md_restart_base >= 3) {
					md_restart_base = stalls;
					md_restart_want = 1;
					printf("LAPIS DPMAIF: k336: UL stall %u: the modem is restarted (%u of %u) as soon as no call is on; "
					    "TX %llu RX %llu\n", stalls, md_restarts + 1, md_restart_max, dp_cell_tx, dp_cell_rx);
				}
				if (stalls - dp_pdn_at_stall >= 2 && dp_pdn_cycle == 0 && dp_pdn_cycles < dp_pdn_max) {
					dp_pdn_at_stall = stalls;
					dp_pdn_cycle = 1;
					printf("LAPIS DPMAIF: k314: UL stall %u: the data call goes off and on again (cycle %u of %u)\n",
					    stalls, dp_pdn_cycles + 1, dp_pdn_max);
				}
				if (stalls - dp_reset_at_stall >= 2 && dp_hw_resets < dp_hw_reset_max) {
					/* k298: k297 moved to txq1..3 and none of them sent even one packet: the UL engine is stuck */
					dp_reset_at_stall = stalls;
					sameq[wq] = 0;
					lastq[wq] = 0;
					dp_hw_reset();
					return 0;
				}
				sameq[wq] = 0;
			}
		} else {
			sameq[wq] = 0;
		}
		lastq[wq] = ul;
	}
	wr = DPR(dp_dl_sram, 0x60) & 0x3ffff;
	while (dp_pit_rd != wr && wr < DP_PIT_N && cnt < 256) {
		volatile uint32_t *e = (volatile uint32_t *)(dp_mem + DP_PIT_OFF + 16 * dp_pit_rd);
		uint32_t w0 = e[0], w1 = e[1], w2 = e[2];

		/*
		 * k321: DPMAIF v3 PIT entries carry pit_seq (word 3 bits 0-7, 0..0xfe without LRO): Android's
		 * dpmaif_rxq_check_pit_seq reads an entry only when its seq is the expected one. We never checked: an entry
		 * the hardware had counted but not yet written (or an old lap's) was taken as new, and the PIT/BAT counts we
		 * gave back went wrong (k320: DL L2 0x8 = PIT count length error at 5 MB/s, then RX and UL stopped).
		 * Not the expected seq: stop here and read it again at the next poll.
		 */
		if (dp_pit_seq_on) {
			uint32_t sq = e[3] & 0xff;

			if (sq != dp_pit_seq && (dp_pit_seq_same_rd == dp_pit_rd + 1) && ++dp_pit_seq_polls >= 400) {
				/* ~1 s on the same entry: take its seq (the first entry, or a seq we got wrong), said */
				printf("LAPIS DPMAIF: k321: PIT %u still seq %u after ~1 s (expected %u): taken\n", dp_pit_rd, sq, dp_pit_seq);
				dp_pit_seq = sq;
			}
			if (sq != dp_pit_seq) {
				if (dp_pit_seq_same_rd != dp_pit_rd + 1) {
					dp_pit_seq_same_rd = dp_pit_rd + 1;
					dp_pit_seq_polls = 0;
				}
				dp_pit_seq_waits++;
				if (dp_pit_seq_said < 12) {
					dp_pit_seq_said++;
					printf("LAPIS DPMAIF: k321: PIT %u seq %u, expected %u (wr %u): waiting (%llu)\n", dp_pit_rd, sq,
					    dp_pit_seq, wr, dp_pit_seq_waits);
				}
				break;
			}
			dp_pit_seq = dp_pit_seq == 0xfe ? 0 : dp_pit_seq + 1;
		}

		if (w0 & 1) {
			ch = (w0 >> 16) & 0xff;
		} else {
			uint32_t frag = (w0 >> 2) & 1, len = w0 >> 16;
			uint64_t pa = (uint64_t)w1 | ((uint64_t)(w2 & 0xff) << 32);

			if (!frag && ch == (uint32_t)dp_ccmni && len > 0 && len <= sizeof(buf) && pa >= DP_PA &&
			    pa + len <= DP_PA + DP_SIZE) {
				for (uint32_t k = 0; k < len; k++) {
					buf[k] = dp_mem[pa - DP_PA + k];
				}
				dp_cell_rx++;
				dp_rx_bytes += len;
				got++;
				receive(1, buf, len);
			} else {
				dp_cell_rx_drop++;
			}
			if (frag) {
				nf++;
			} else {
				nb++;
			}
		}
		dp_pit_rd = (dp_pit_rd + 1) % DP_PIT_N;
		cnt++;
	}
	/*
	 * k291: k290 downloaded ~29 MB at ~1.9 MB/s for 3 min, then ~10 KB/s at 3-4 bars: every 10 s while anything
	 * moves, one line: packets and bytes each way, the rings (PIT wr/rd, BAT rd/wr), DL/UL status, drops.
	 */
	{
		static uint64_t next_ns, rx0, tx0, rxb0;
		uint64_t now;

		absolutetime_to_nanoseconds(mach_absolute_time(), &now);
		if (next_ns == 0) {
			next_ns = now + 10000000000ULL;
		} else if (now >= next_ns) {
			if (dp_cell_rx != rx0 || dp_cell_tx != tx0) {
				printf("LAPIS DPMAIF 10s: RX +%llu (%llu KB/s), TX +%llu, drops rx %llu tx %llu; PIT wr %u rd %u, "
				    "BAT rd %u wr %u, DL L2 %#x, UL L2 %#x, UL ch0 %#x, DL dbg %#x, ARB0 %#x, AP IP busy %#x, UL mask %#x, ARB0 re-armed %llu, PIT seq waits %llu, ACKs on txq1 %llu (txq1 %#x)\n",
				    dp_cell_rx - rx0, (dp_rx_bytes - rxb0) / 10240, dp_cell_tx - tx0, dp_cell_rx_drop, dp_cell_tx_drop,
				    DPR(dp_dl_sram, 0x60) & 0x3ffff, dp_pit_rd, DPR(dp_dl_sram, 0xd8) & 0xffff,
				    DPR(dp_dl_sram, 0xdc) & 0xffff, DPR(dp_pd_misc, 0x50), DPR(dp_pd_misc, 0x00), DPR(dp_ul_sram, 0xe0 + 4 * dp_txq),
				    DPR(dp_pd_dl, 0xb4), DPR(dp_ao_ul, 0x1c), DPR(dp_pd_misc, 0x60), DPR(dp_ao_ul, 0x80), dp_arb_rearm, dp_pit_seq_waits, dp_ack_sent, DPR(dp_ul_sram, 0xe4));
			dp_dvfsrc_say(now, 0);
			dp_md_side("10 s");
			{
				static int dvfs_first;

				if (!dvfs_first) {
					dvfs_first = 1;
					dp_dvfs_dump("first");
				}
			}
			{
				static uint64_t load_rx;
				static unsigned load_dumps;

				if (dp_cell_rx - load_rx >= 1000 && load_dumps < 4) {
					char w[16];

					snprintf(w, sizeof(w), "load%u", ++load_dumps);
					dp_android_dump(w);
				}
				load_rx = dp_cell_rx;
			}
			printf("LAPIS DPMAIF: k333: ISR done %llu pwr %llu err %llu, mask %#x; 4-DRB packets %llu, ARB1 %#x set %llu, CG_EN %#x, UL dbg %#x; txq0 %#x txq1 %#x, ARB0 waits %llu, left busy %llu, re-armed while on the other queue %llu\n",
			    dp_isr_done, dp_isr_pwr, dp_isr_err, DPR(dp_ao_ul, 0x80), dp_blk4_n, DPR(dp_pd_ul, 0x14), dp_arb1_set, DPR(dp_pd_misc, 0x68), DPR(dp_pd_ul, 0x88), DPR(dp_ul_sram, 0xe0), DPR(dp_ul_sram, 0xe4), dp_arb_idle_wait, dp_arb_busy, dp_arb_other);
			}
			rx0 = dp_cell_rx; tx0 = dp_cell_tx; rxb0 = dp_rx_bytes;
			next_ns = now + 10000000000ULL;
		}
	}
	if (cnt) {
		(void)dp_dl_add(0x24, cnt, "PIT add");
		if (nb) {
			(void)dp_dl_add(0x04, nb, "BAT add");
		}
		if (nf) {
			(void)dp_dl_add(0x04, nf | (1u << 16), "FRG add");
		}
	}
	return got;
}

static void
lapis_dp_status(char *to, size_t size)
{
	snprintf(to, size, "TX %llu (trimmed %llu, dropped %llu), RX %llu (dropped %llu), PIT rd %u, UL ch0 %#x, UL L2 %#x",
	    dp_cell_tx, dp_cell_trim, dp_cell_tx_drop, dp_cell_rx, dp_cell_rx_drop, dp_pit_rd, DPR(dp_ul_sram, 0xe0), DPR(dp_pd_misc, 0x00));
}

static void
dp_cell_up(void)
{
	uint32_t a = (uint32_t)dp_ip[0] << 24 | (uint32_t)dp_ip[1] << 16 | (uint32_t)dp_ip[2] << 8 | dp_ip[3];
	uint32_t d1 = (uint32_t)dp_dns[0] << 24 | (uint32_t)dp_dns[1] << 16 | (uint32_t)dp_dns[2] << 8 | dp_dns[3];
	uint32_t d2 = (uint32_t)dp_dns2[0] << 24 | (uint32_t)dp_dns2[1] << 16 | (uint32_t)dp_dns2[2] << 8 | dp_dns2[3];

	dp_tx_t = -1;
	dp_cell = 1;
	lapis_cell_attach();
	lapis_cell_session(true, a, 0, 0, d1, d2, 1500);
}

/* k272: a message from the modem on a MIPC channel: header and every TLV said */
static void
mipc_rx(uint32_t ch, const uint8_t *b, uint32_t n)
{
	uint32_t magic;
	uint16_t id, tx, plen;

	if (n < 16) {
		return;
	}
	memcpy(&magic, b, 4);
	memcpy(&id, b + 10, 2);
	memcpy(&tx, b + 12, 2);
	memcpy(&plen, b + 14, 2);
	/* k366: with our client open the modem sends indications: each id said once, IMS / WFC (0x4axx, 0x4bxx) always */
	static uint8_t ind_seen[0x1000];
	int quiet = 0;

	if (id >= 0x4000 && id < 0x5000 && (id & 0xff00) != 0x4a00 && (id & 0xff00) != 0x4b00) {
		quiet = ind_seen[id - 0x4000];
		ind_seen[id - 0x4000] = 1;
	}
	if (quiet) {
		return;
	}
	printf("LAPIS MIPC <: ch %u id %#06x txid %#x sim %u flag %u, %u bytes of TLVs%s\n", ch, id, tx, b[8], b[9], plen,
	    magic == 0x24541984u ? "" : " (bad magic)");
	int is_ims = tx == ims_act_tx;  /* k362: the ims PDN's CNF: not the internet call's */
	uint32_t sp_idx = 0, sp_lo = 0, sp_hi = 0;      /* k365: INTERNAL_EIPSPI_CMD */

	for (uint32_t o = 16; o + 4 <= n && o + 4 <= 16u + plen;) {
		uint16_t t, l;
		char hx[3 * 24 + 1];

		memcpy(&t, b + o, 2);
		memcpy(&l, b + o + 2, 2);
		uint32_t m = l < 24 ? l : 24;
		/*
		 * k367: k366 RESULT: with our client open (INTERNAL_OPEN) the modem marks the PDN's address TLVs secret
		 * (bit 15: 0x8104 / 0x810e / 0x810f / 0x8121): en1 never got its address and data never came up. The bit is
		 * a flag, not part of the type: it is dropped for matching (and the address bytes are no longer said).
		 */
		int secret = (t & 0x8000) != 0 && t < 0xfff0;

		t = secret ? (uint16_t)(t & 0x7fff) : t;

		for (uint32_t k = 0; k < m && o + 4 + k < n; k++) {
			snprintf(hx + 3 * k, 4, "%02x ", b[o + 4 + k]);
		}
		hx[3 * m] = 0;
		if (secret) {
			printf("LAPIS MIPC <:   tlv %#06x (secret) len %u: not said\n", t, l);
		} else {
			printf("LAPIS MIPC <:   tlv %#06x len %u: %s%s\n", t, l, hx, l > 24 ? "..." : "");
		}
		if (id == 0x0202 && !is_ims && tx == mipc_want_tx && l == 4 && o + 8 <= n) {      /* k273: the PDN's address */
			if (t == 0x0104) {      /* k281: the PDN's own address (= +EIF ifup, +CGPADDR); 0x0121 is another one */
				memcpy(dp_ip, b + o + 4, 4);
				dp_have_ip = 1;
			} else if (t == 0x010e) {
				memcpy(dp_dns, b + o + 4, 4);
			} else if (t == 0x010f) {
				memcpy(dp_dns2, b + o + 4, 4);
			} else if (t == 0x012a) {
				dp_ccmni = (int)(b[o + 4] % 100);
				inet_eif = (int)b[o + 4];       /* k377 */
			}
		}
		if (id == 0x8305 && l == 4 && o + 8 <= n) {
			uint32_t v;

			memcpy(&v, b + o + 4, 4);
			if (t == 0x0100) {
				sp_idx = v;
			} else if (t == 0x0106) {
				sp_lo = v;
			} else if (t == 0x0107) {
				sp_hi = v;
			}
		}
		if (id == 0x0202 && !is_ims && tx == mipc_want_tx && t == 0x0100 && l == 1 && o + 5 <= n) {
			dp_call_id = b[o + 4];  /* k314: for DATA_DEACT_CALL_REQ */
		}
		if (t == 0 && l == 4 && id < 0x4000 && tx == mipc_want_tx) {     /* k372: odd CNF ids too (0x0a01) */
			uint32_t r;

			memcpy(&r, b + o + 4, 4);
			mipc_result = (int)r;
		}
		o += (4u + l + 7u) & ~7u;
	}
	if (id == 0x8305) {
		mipc_eipspi_rsp(b[8], tx, sp_idx, sp_lo, sp_hi);
		return;
	}
	if (id < 0x4000 && tx == mipc_want_tx) {
		mipc_got_cnf = 1;
		at_busy = 0;
		printf("LAPIS MIPC: answer to txid %#x: result %d%s\n", tx, mipc_result, mipc_result == 0 ? " (OK)" : "");
		if (is_ims) {
			printf("LAPIS IMS: k362: the ims PDN: %s (result %d)\n", mipc_result == 0 ? "UP" : "refused", mipc_result);
			return;
		}
		if (id == 0x0202 && mipc_result == 0 && modem_dpmaif && !dp_on && dp_have_ip) {
			/* k279: k273-k278 set the AP side up before the modem's own DPMAIF set-up (20-30 s after boot, which
			 * rewrites AP registers too) and every send was "MD not ready": set it up now, after the PDN is up */
			printf("LAPIS DPMAIF: PDN up: AP side set up now (after the modem's own DPMAIF set-up)\n");
			arb_watch("PDN up, before dp_start", 1);
			dp_start();
		}
		if (id == 0x0202 && mipc_result == 0 && dp_cell && dp_pdn_cycle == 3) {
			dp_pdn_cycle = 0;
			printf("LAPIS DPMAIF: k314: the data call is back (call id %d): en1 updated; UL ch0 %#x, UL L2 %#x\n",
			    dp_call_id, DPR(dp_ul_sram, 0xe0 + 4 * dp_txq), DPR(dp_pd_misc, 0x00));
			dp_cell_up();
		}
		if (id == 0x0204 && tx == mipc_want_tx) {
			printf("LAPIS DPMAIF: k314: data call off: result %d; UL ch0 %#x, UL L2 %#x\n", mipc_result,
			    DPR(dp_ul_sram, 0xe0 + 4 * dp_txq), DPR(dp_pd_misc, 0x00));
		}
		if (id == 0x0202 && mipc_result == 0 && dp_on && dp_have_ip && !dp_cell) {
			/* k285: the PDN up and DPMAIF ready (k284: DNS and pings answered on its ccmni): en1 on it */
			printf("LAPIS DPMAIF: PDN up on ccmni%d (LHIF mapping ccmni%u): en1 on it\n", dp_ccmni, dp_map_if);
			dp_cell_up();
		}
	}
}

/* k245: speech messages to the modem on ccci_aud (tx ch 5, queue 0), as the Android HAL writes them.
 * k248: one sequence for the channel, from 0: k247's payload went with seq 0x100 and the modem asserted
 * (nccci ccci_error_code.c 168, 0x201 ch 5 seq 0x100). */
static uint16_t sph_seq;
static void md_seqs_reset(void);
static void
send_sph_mailbox(uint16_t msg_id, uint16_t p16, uint32_t p32)
{
	static uint32_t pkt[4];

	pkt[0] = 0xffffffffu;
	pkt[1] = ((uint32_t)msg_id << 16) | p16;
	pkt[2] = 5u | ((uint32_t)(sph_seq++ & 0x7fff) << 16) | (1u << 31);
	pkt[3] = p32;
	printf("LAPIS SPH >: mailbox %#x p16 %#x p32 %#x -> %s\n", msg_id, p16, p32, ring_put(0, pkt, 16) == 0 ? "sent" : "NOT sent");
}

static void
send_sph_payload(uint16_t msg_id, uint16_t type, const void *data, uint16_t size)
{
	static uint32_t pkt[64];
	uint16_t *h = (uint16_t *)&pkt[4];

	pkt[0] = 0;
	pkt[1] = 16u + 6u + size;
	pkt[2] = 5u | ((uint32_t)(sph_seq++ & 0x7fff) << 16) | (1u << 31);
	pkt[3] = (uint32_t)(size + 6u) | ((uint32_t)msg_id << 16);
	h[0] = 0xa2a2;
	h[1] = type;
	h[2] = size;
	memcpy(&h[3], data, size);
	printf("LAPIS SPH >: payload %#x type %#x %u bytes -> %s\n", msg_id, type, size,
	    ring_put(0, pkt, 16u + 6u + size) == 0 ? "sent" : "NOT sent");
}

/*
 * k305: the speech enhancement parameters, made by Android's own parser (libspeechparser_vendor.so getParamBuffer,
 * run on Android by tools/lapis_usip/sphgen with MDVERSION 0x3000; blobs in lapis_sph_param.h, not in git) and put
 * where Android's SpeechExtMemUSIP would put them: the modem's USIP share memory (runtime data feature 31: MD
 * 0x4a500000 = AP 0x8a500000), parameter region at +0x4000 (the modem's own header there: [0xc20] = 0xc28,
 * [0xc24] = 0x4000). The SPH_ON / 0x2f7b info then says where: [4] = 2 (USIP), [5] = offset ? 1 : 2, [0x14] offset,
 * [0x18] length (SpeechDriverNormal::configSpeechInfo). Android itself sends none on this phone (its ADSP does the
 * enhancement), so the modem has run on defaults. lapiscall_param=0: none.
 */
#include "lapis_sph_param.h"
static int call_param = 1, sph_param_spk = -1;
static volatile uint8_t *sph_usip;

static uint32_t
sph_param_put(bool spk)
{
	const uint8_t *src = spk ? lapis_sph_spk : lapis_sph_rcv;
	uint32_t n = spk ? lapis_sph_spk_len : lapis_sph_rcv_len;

	if (!call_param) {
		return 0;
	}
	if (sph_usip == NULL) {
		sph_usip = (volatile uint8_t *)ml_io_map(0x8a500000, 0x10000);
	}
	uint32_t h0 = *(volatile uint32_t *)(sph_usip + 0xc20), h1 = *(volatile uint32_t *)(sph_usip + 0xc24);
	if (h0 != 0xc28 || h1 != 0x4000 || n > 0xbfe0) {
		printf("LAPIS SPH: k305: USIP header %#x %#x (not 0xc28 0x4000): no parameters\n", h0, h1);
		return 0;
	}
	for (uint32_t i = 0; i < n; i++) {
		sph_usip[0x4000 + i] = src[i];
	}
	__builtin_arm_dsb(0xf);
	sph_param_spk = spk;
	printf("LAPIS SPH: k305: %s parameters (%#x bytes) written to USIP +0x4000\n", spk ? "speaker" : "earpiece", n);
	return n;
}

static void
sph_info_param(uint8_t *info, bool spk)
{
	uint32_t n = sph_param_put(spk), off = 0;

	if (n == 0) {
		return;
	}
	info[4] = 2;
	info[5] = off ? 1 : 2;
	memcpy(&info[0x14], &off, 4);
	memcpy(&info[0x18], &n, 4);
}

static void
send_sph_on(void)
{
	uint8_t info[0x80] = { 0 };

	info[0] = 0;    /* application: normal call */
	info[1] = 0;    /* bt info: none */
	info[2] = (uint8_t)sph_rate_now;        /* k312: rate enum per call (was 0 = 8 kHz) */
	printf("LAPIS SPH: k312: speech rate enum %d (%s)\n", sph_rate_now,
	    sph_rate_now == 0 ? "8 kHz" : sph_rate_now == 1 ? "16 kHz" : sph_rate_now == 2 ? "32 kHz" : "48 kHz");
	info[3] = 0;    /* opendsp: no, the modem does the speech enhancement */
	info[5] = 0;    /* param emi valid: no */
	if (call_enh) {
		/*
		 * k302: the modem's own speech enhancement (echo cancel, noise reduction), never asked for before: the
		 * k301 call had echo both ways and hiss. As SpeechDriverNormal: SetSpeechEnhancementMask (mailbox 0x2f2c,
		 * p16 = speechEnhancementMaskWrapper: 0x02 always | 0x01 | 0x04 | 0x10) and SetSpeechEnhancement(true)
		 * (0x2f23, p16 1). The modem reads its speech NVRAM (SP80..SP84) itself. lapiscall_enh=0: neither.
		 */
		send_sph_mailbox(0x2f2c, 0x17, 0);
		send_sph_mailbox(0x2f23, 1, 0);
	}
	sph_info_param(info, lapis_call_speaker != 0);
	send_sph_payload(0x2f20, 0x19, info, sizeof(info));
}

/* k305: the output changed in a call: new parameters and the speech info again (as updateSpeechParam, 0x2f7b) */
static void
send_sph_param_update(void)
{
	uint8_t info[0x80] = { 0 };

	info[2] = (uint8_t)sph_rate_now;        /* k312: as SPH_ON */
	sph_info_param(info, lapis_call_speaker != 0);
	if (info[4] == 2) {
		send_sph_payload(0x2f7b, 0x19, info, sizeof(info));
	}
}

static int modem_fs_join;
static uint32_t fs_join[0x1800], fs_join_len, fs_join_pieces, fs_join_said;

static void
serve_queues(volatile uint32_t *ccif, uint32_t rch)
{
	static uint32_t msg[0x1400];

	ccif[0x14 / 4] = rch & 0x7fff;
	for (int q = 0; q < 15; q++) {
		int n;

		if (!((rch >> q) & 1)) {
			continue;
		}
		while ((n = ring_take(q, msg, 0x1400)) >= 16) {
			uint32_t ch = msg[2] & 0xffff;

			if (!modem_quiet) {
				printf("LAPIS RX: q%d %d bytes: data %08x %08x ch %u seq %u reserved %#x\n", q, n, msg[0], msg[1], ch,
				    (msg[2] >> 16) & 0x7fff, msg[3]);
			}
			if (ch == 32 && n >= 24) {
				serve_rpc(msg, n);
			} else if (ch == 4 && modem_sph) {
				const uint8_t *b = (const uint8_t *)msg;
				char hx[3 * 48 + 1];
				uint32_t k, m = (uint32_t)n < 48 ? (uint32_t)n : 48;

				for (k = 0; k < m; k++) {
					snprintf(hx + 3 * k, 4, "%02x ", b[k]);
				}
				hx[3 * m] = 0;
				printf("LAPIS SPH <: %d bytes: %s\n", n, hx);
			} else if (ch == 10 && modem_at && n > 16) {
				say_at_text((const uint8_t *)&msg[4], (uint32_t)n - 16);
			} else if (ch >= 214 && ch <= 232 && (ch & 1) == 0 && n > 16) {
				mipc_rx(ch, (const uint8_t *)&msg[4], (uint32_t)n - 16);   /* k272: MIPC0..9 RX */
			} else if (ch == 14 && n >= 20 && modem_fs_join && ((msg[0] & 0x80000000u) || fs_join_len)) {
				/* k233: a request split over packets */
				uint32_t add = fs_join_len ? (uint32_t)n - 20 : (uint32_t)n;
				const uint8_t *src = (const uint8_t *)msg + (fs_join_len ? 20 : 0);

				if (fs_join_len + add > sizeof(fs_join)) {
					printf("LAPIS FS: split request too long (%u + %u), dropped\n", fs_join_len, add);
					fs_join_len = 0;
					continue;
				}
				memcpy((uint8_t *)fs_join + fs_join_len, src, add);
				fs_join_len += add;
				fs_join_pieces++;
				if (!(msg[0] & 0x80000000u)) {
					uint32_t tot = fs_join_len;

					memcpy(fs_join, msg, 16);
					if (fs_join_said++ < 6) {
						printf("LAPIS FS: split request joined: %u pieces, %u bytes, op %#x\n", fs_join_pieces, tot, fs_join[4]);
					}
					fs_join_len = 0;
					fs_join_pieces = 0;
					serve_fs(fs_join, (int)tot);
				}
			} else if (ch == 14 && n >= 24 && modem_fs_probe) {
				serve_fs(msg, n);
			} else if (n > 16) {
				say_bytes("payload", &msg[4], (uint32_t)(n - 16) < 48 ? (uint32_t)(n - 16) : 48);
			}
		}
	}
}

/* k234: only its text logs (Z:\\nv_boot_trace, X:\\nv_mini_dump) */
static int
is_modem_log(const char *p)
{
	size_t n = strlen(p);

	return (n >= 13 && strcmp(p + n - 13, "nv_boot_trace") == 0) || (n >= 12 && strcmp(p + n - 12, "nv_mini_dump") == 0);
}

/* k230: the modem's own log text, line by line, digits masked */
static int modem_fs_saylog, modem_fs_opmark, modem_fs_ex, modem_fs_split, modem_fs_noassert;
static uint32_t fs_split_said;

static void
say_modem_log(const char *file, const uint8_t *t, uint32_t n)
{
	char line[200];
	uint32_t k = 0, digits = 0;

	for (uint32_t i = 0; i <= n; i++) {
		uint8_t c = i < n ? t[i] : '\n';

		if (c == '\n' || c == 0 || k >= sizeof(line) - 2) {
			if (k > 0) {
				line[k] = 0;
				printf("LAPIS MDLOG %c: %s\n", file[0], line);
			}
			k = 0;
			digits = 0;
			continue;
		}
		if (c < 0x20 || c > 0x7e) {
			c = '.';
		}
		if (c >= '0' && c <= '9') {
			digits++;
			if (digits >= 6) {
				for (uint32_t j = k - (digits - 1); j < k; j++) {
					line[j] = '#';
				}
				c = '#';
			}
		} else {
			digits = 0;
		}
		line[k++] = (char)c;
	}
}

/* k224: the modem's file system requests (ccci_fsd's), said and answered "not found"; k225: served (lapis_nvfs.h) */
static uint16_t fs_seq;

/*
 * k337: a restarted modem counts every CCCI channel's sequence from 0 again (k336's restart: our RPC reply went out with
 * seq 0x46 on ch 0x21, the modem asserted in nccci ccci_error_code.c 168 "0x201 0x21 0x46"); ours restart too.
 */
static void
md_seqs_reset(void)
{
	rpc_seq = 0;
	at_seq = 0;
	mipc_seq = 0;
	sph_seq = 0;
	fs_seq = 0;
}
static uint32_t fs_rep[0x1200];
static uint8_t fs_data[0x4000];

static void
fs_reply(const uint32_t *m, uint32_t op, uint32_t n, const uint32_t *len, const void *const *ptr)
{
	uint32_t o = 6;

	fs_rep[0] = m[0] & 0x7fffffff;
	fs_rep[2] = 15u | ((uint32_t)(fs_seq++ & 0x7fff) << 16) | (modem_fs_noassert ? 0 : (1u << 31));
	fs_rep[3] = m[3];
	fs_rep[4] = modem_fs_opmark ? (op | 0xffff0000u) : op;
	fs_rep[5] = n;
	for (uint32_t i = 0; i < n; i++) {
		uint32_t w = (len[i] + 3) / 4;

		if (o + 1 + w > sizeof(fs_rep) / 4) {
			printf("LAPIS FS: reply too long\n");
			return;
		}
		fs_rep[o] = len[i];
		fs_rep[o + 1 + (w ? w - 1 : 0)] = 0;
		if (len[i]) {
			memcpy(&fs_rep[o + 1], ptr[i], len[i]);
		}
		o += 1 + w;
	}
	fs_rep[1] = o * 4;
	if (modem_fs_split && o * 4 > 0xd94) {
		/* k234: md_fsd's split: header + op word + <= 0xd80 bytes of the body per piece */
		static uint32_t piece[(0xd94 + 3) / 4];
		const uint8_t *body = (const uint8_t *)&fs_rep[5];
		uint32_t left = o * 4 - 20, at = 0, pieces = 0;

		while (left > 0) {
			uint32_t chunk = left > 0xd80 ? 0xd80 : left;

			piece[0] = (fs_rep[0] & 0x7fffffffu) | (left > 0xd80 ? 0x80000000u : 0);
			piece[1] = chunk + 20;
			piece[2] = 15u | ((uint32_t)(fs_seq++ & 0x7fff) << 16) | (modem_fs_noassert ? 0 : (1u << 31));
			piece[3] = fs_rep[3];
			piece[4] = fs_rep[4];
			memcpy(&piece[5], body + at, chunk);
			if (ring_put(4, piece, chunk + 20) != 0) {
				printf("LAPIS FS: op %#x reply piece %u NOT sent\n", op, pieces);
				return;
			}
			at += chunk;
			left -= chunk;
			pieces++;
		}
		if (fs_split_said++ < 6) {
			printf("LAPIS FS: op %#x reply %u bytes sent in %u pieces\n", op, o * 4, pieces);
		}
		return;
	}
	if (ring_put(4, fs_rep, o * 4) != 0) {
		printf("LAPIS FS: op %#x reply NOT sent\n", op);
	}
}

static void
serve_fs(uint32_t *m, int n)
{
	uint32_t op = m[4], argc = m[5], off = 6, alen[8] = { 0 }, na = 0;
	const uint8_t *arg[8] = { NULL };
	char path[256] = "";
	static uint32_t fs_count, cmpt_said, read_said;
	int32_t ret = FS_FILE_NOT_FOUND, r2 = 0;
	uint32_t rl[3];
	const void *rp[3];

	for (uint32_t a = 0; a < argc && a < 8 && (int)(off * 4 + 4) <= n; a++) {
		alen[a] = m[off];
		arg[a] = (const uint8_t *)&m[off + 1];
		if ((int)((off + 1) * 4 + alen[a]) > n) {
			break;
		}
		off += 1 + (alen[a] + 3) / 4;
		na++;
	}
#define I32(k) (na > (k) && alen[k] >= 4 ? *(const int32_t *)arg[k] : 0)
	if (!modem_fs_serve) {
		goto probe;
	}
	if (nvfs_init() != 0) {
		printf("LAPIS FS: no volumes; answering not found\n");
		goto probe;
	}
	fs_count++;
	switch (op) {
	case 0x1001:    /* OPEN */
		if (na < 2 || nvfs_path(arg[0], alen[0], path, sizeof(path)) != 0) {
			ret = FS_INVALID_FILENAME;
		} else {
			ret = nvfs_open(path, (uint32_t)I32(1));
		}
		printf("LAPIS FS: #%u OPEN %s flags %#x -> %d\n", fs_count, path, (uint32_t)I32(1), ret);
		break;
	case 0x1002:    /* SEEK */
		ret = nvfs_seek(I32(0), I32(1), I32(2));
		printf("LAPIS FS: #%u SEEK h%d %d/%d -> %d\n", fs_count, I32(0), I32(1), I32(2), ret);
		break;
	case 0x1003: {  /* READ */
		uint32_t want = (uint32_t)I32(1), got;

		if (want > sizeof(fs_data)) {
			printf("LAPIS FS: READ of %#x capped at %#zx\n", want, sizeof(fs_data));
			want = sizeof(fs_data);
		}
		r2 = nvfs_read(I32(0), fs_data, want);
		got = r2 > 0 ? (uint32_t)r2 : 0;
		ret = r2 < 0 ? r2 : 0;
		printf("LAPIS FS: #%u READ h%d %#x -> %d, %#x bytes\n", fs_count, I32(0), (uint32_t)I32(1), ret, got);
		rl[0] = 4; rp[0] = &ret; rl[1] = 4; rp[1] = &got; rl[2] = got; rp[2] = fs_data;
		fs_reply(m, op, 3, rl, rp);
		return;
	}
	case 0x1004: {  /* WRITE */
		uint32_t wl = (uint32_t)I32(2), done;

		if (na < 3 || wl > alen[1]) {
			wl = na >= 2 ? alen[1] : 0;
		}
		r2 = na >= 2 ? nvfs_write(I32(0), arg[1], wl) : FS_PARAM_ERROR;
		done = r2 > 0 ? (uint32_t)r2 : 0;
		ret = r2 < 0 ? r2 : 0;
		printf("LAPIS FS: #%u WRITE h%d %#x (RAM) -> %d\n", fs_count, I32(0), wl, ret);
		rl[0] = 4; rp[0] = &ret; rl[1] = 4; rp[1] = &done;
		fs_reply(m, op, 2, rl, rp);
		return;
	}
	case 0x1005:    /* CLOSE */
		ret = nvfs_close(I32(0));
		printf("LAPIS FS: #%u CLOSE h%d -> %d\n", fs_count, I32(0), ret);
		break;
	case 0x1006:    /* CLOSEALL */
		for (int i = 0; i < NVFS_HANDLES; i++) {
			nvfs_h[i].used = 0;
		}
		ret = 0;
		printf("LAPIS FS: #%u CLOSEALL\n", fs_count);
		break;
	case 0x1007:    /* CREATEDIR */
	case 0x100f:    /* DELETE */
		if (na >= 1) {
			nvfs_path(arg[0], alen[0], path, sizeof(path));
		}
		ret = 0;
		printf("LAPIS FS: #%u %s %s -> 0 (nothing done)\n", fs_count, op == 0x1007 ? "CREATEDIR" : "DELETE", path);
		break;
	case 0x1009: {  /* GETFILESIZE */
		uint32_t sz = 0;

		ret = nvfs_size(I32(0), &sz);
		printf("LAPIS FS: #%u GETFILESIZE h%d -> %d, %u\n", fs_count, I32(0), ret, sz);
		rl[0] = 4; rp[0] = &ret; rl[1] = 4; rp[1] = &sz;
		fs_reply(m, op, 2, rl, rp);
		return;
	}
	case 0x1010:    /* GETATTRIBUTES */
		if (na < 1 || nvfs_path(arg[0], alen[0], path, sizeof(path)) != 0) {
			ret = FS_INVALID_FILENAME;
		} else {
			ret = nvfs_attr(path);
		}
		printf("LAPIS FS: #%u GETATTRIBUTES %s -> %d\n", fs_count, path, ret);
		break;
	case 0x1012:    /* FINDFIRST */
	case 0x1013: {  /* FINDNEXT */
		static uint8_t ent[52];
		static uint16_t uname[130];
		char name[128] = "";
		uint32_t maxlen = op == 0x1012 ? (uint32_t)I32(3) : (uint32_t)I32(1), k = 0;

		memset(ent, 0, sizeof(ent));
		if (op == 0x1012) {
			if (na < 1 || nvfs_path(arg[0], alen[0], path, sizeof(path)) != 0) {
				ret = FS_INVALID_FILENAME;
			} else {
				ret = nvfs_find_first(path, ent, name, sizeof(name));
			}
		} else {
			struct nvfs_handle *h = nvfs_get(I32(0));

			ret = h == NULL || !h->find ? FS_INVALID_FILE_HANDLE : nvfs_find_next(h, ent, name, sizeof(name));
		}
		if (ret >= 0) {
			for (k = 0; name[k] && k < 128 && (maxlen == 0 || k < maxlen); k++) {
				uname[k] = (uint8_t)name[k];
			}
			uname[k] = 0;
		}
		printf("LAPIS FS: #%u %s %s%s -> %d %s\n", fs_count, op == 0x1012 ? "FINDFIRST" : "FINDNEXT", path,
		    op == 0x1013 ? "" : "", ret, name);
		rl[0] = 4; rp[0] = &ret; rl[1] = 52; rp[1] = ent; rl[2] = ret >= 0 ? k * 2 + 2 : 0; rp[2] = uname;
		fs_reply(m, op, 3, rl, rp);
		return;
	}
	case 0x1021:    /* RESTORE (from the bin region): nothing to do when the file is there */
		if (!modem_fs_restore) {
			goto probe;
		}
		if (na < 1 || nvfs_path(arg[0], alen[0], path, sizeof(path)) != 0) {
			ret = FS_INVALID_FILENAME;
		} else {
			ret = nvfs_attr(path);
			ret = ret == FS_ATTR_ARCHIVE ? 0 : ret < 0 ? ret : FS_ACCESS_DENIED;
		}
		printf("LAPIS FS: #%u RESTORE %s (args %#x %#x) -> %d%s\n", fs_count, path, (uint32_t)I32(1), (uint32_t)I32(2), ret,
		    ret == 0 ? " (file is there, left as it is)" : "");
		break;
	case 0x100c: {  /* MOVE (src, dst, flags): a copy into a RAM file */
		char dst[256] = "";
		int32_t hs, hdst = -1;
		uint32_t fl = na >= 3 && alen[2] >= 4 ? (uint32_t)I32(2) : 0, total = 0;

		if (!modem_fs_ex || na < 2 || nvfs_path(arg[0], alen[0], path, sizeof(path)) != 0 ||
		    nvfs_path(arg[1], alen[1], dst, sizeof(dst)) != 0) {
			goto probe;
		}
		hs = nvfs_open(path, 0x100);
		ret = hs;
		if (hs >= 0) {
			hdst = nvfs_open(dst, 0x20000);
			ret = hdst;
		}
		while (hs >= 0 && hdst >= 0) {
			int32_t got = nvfs_read(hs, fs_data, sizeof(fs_data));

			if (got <= 0) {
				ret = got;
				break;
			}
			ret = nvfs_write(hdst, fs_data, (uint32_t)got);
			if (ret < 0) {
				break;
			}
			total += (uint32_t)got;
		}
		if (hs >= 0) {
			nvfs_close(hs);
		}
		if (hdst >= 0) {
			nvfs_close(hdst);
		}
		if (ret > 0) {
			ret = 0;
		}
		printf("LAPIS FS: #%u MOVE %s -> %s flags %#x -> %d (%u bytes copied, in RAM)\n", fs_count, path, dst, fl, ret, total);
		break;
	}
	case 0x1026:    /* CMPT_READ_EX */
		if (!modem_fs_ex) {
			goto probe;
		}
		OS_FALLTHROUGH;
	case 0x1022:    /* CMPT_READ */
	case 0x1024: {  /* CMPT_WRITE */
		const int32_t *c = na >= 2 && alen[1] >= 44 ? (const int32_t *)arg[1] : NULL;
		uint32_t bits = c ? (uint32_t)c[0] : 0, done = 0, fsize = 0, cnt = 0;
		int32_t res[2] = { 0, 0 }, hd, e = 0;
		int wr = op == 0x1024;

		if (!modem_fs_cmpt || c == NULL || nvfs_path(arg[0], alen[0], path, sizeof(path)) != 0) {
			goto probe;
		}
		hd = wr ? c[8] : c[10];
		if (bits & 1) {
			hd = nvfs_open(path, (uint32_t)c[3]);
			if (hd < 0) {
				e = hd;
				goto cmpt_done;
			}
			done |= 1;
		}
		if (nvfs_get(hd) == NULL) {
			e = FS_INVALID_FILE_HANDLE;
			goto cmpt_done;
		}
		if (!wr && (bits & 2)) {
			e = nvfs_size(hd, &fsize);
			if (e < 0) {
				goto cmpt_done;
			}
			done |= 2;
		}
		if (bits & 4) {
			e = nvfs_seek(hd, wr ? c[4] : c[5], wr ? c[5] : c[6]);
			if (e < 0) {
				goto cmpt_done;
			}
			e = 0;
			done |= 4;
		}
		if (!wr && (bits & 8)) {
			uint32_t want = (uint32_t)c[8];

			if (want > sizeof(fs_data)) {
				want = sizeof(fs_data);
			}
			e = nvfs_read(hd, fs_data, want);
			if (e < 0) {
				goto cmpt_done;
			}
			cnt = (uint32_t)e;
			e = 0;
			done |= 8;
		}
		if (wr && (bits & 0x20)) {
			uint32_t wl = na >= 3 ? alen[2] : 0;

			if (modem_fs_saylog && na >= 3 && is_modem_log(path)) {
				say_modem_log(path, arg[2], wl);
			}

			e = nvfs_write(hd, arg[2], wl);
			if (e < 0) {
				goto cmpt_done;
			}
			cnt = (uint32_t)e;
			e = 0;
			done |= 0x20;
		}
		if (bits & 0x10) {
			e = nvfs_close(hd);
			if (e < 0) {
				goto cmpt_done;
			}
			done |= 0x10;
		}
cmpt_done:
		if (e < 0 && (done & 1) && !(done & 0x10)) {
			nvfs_close(hd);
		}
		res[0] = (int32_t)done;
		res[1] = e;
		if (e != 0 || (wr ? cmpt_said < (modem_ovl512 ? 400u : 8u) : read_said++ < 80)) {
			printf("LAPIS FS: #%u CMPT_%s %s bits %#x flags %#x off %d/%d len %u h%d -> done %#x err %d, %u bytes%s\n",
			    fs_count, wr ? "WRITE" : op == 0x1026 ? "READ_EX" : "READ", path, bits, (uint32_t)c[3], wr ? c[4] : c[5], wr ? c[5] : c[6],
			    wr ? (na >= 3 ? alen[2] : 0) : (uint32_t)c[8], hd, done, e, cnt, !wr && (bits & 2) ? " (size given)" : "");
			if (wr) {
				cmpt_said++;
			}
		}
		if (wr) {
			rl[0] = 8; rp[0] = res; rl[1] = 4; rp[1] = &hd; rl[2] = 4; rp[2] = &cnt;
			fs_reply(m, op, 3, rl, rp);
		} else if (op == 0x1026) {
			int32_t hx = (bits & 1) && !(done & 1) ? e : hd;
			uint32_t rl5[5] = { 8, 4, 4, cnt, 4 };
			const void *rp5[5] = { res, &fsize, &cnt, fs_data, &hx };

			fs_reply(m, op, 5, rl5, rp5);
		} else {
			uint32_t rl4[4] = { 8, 4, 4, cnt };
			const void *rp4[4] = { res, &fsize, &cnt, fs_data };

			fs_reply(m, op, 4, rl4, rp4);
		}
		return;
	}
	case 0x1014:    /* FINDCLOSE */
		ret = nvfs_close(I32(0));
		printf("LAPIS FS: #%u FINDCLOSE h%d -> %d\n", fs_count, I32(0), ret);
		break;
	default:
		goto probe;
	}
	rl[0] = 4;
	rp[0] = &ret;
	fs_reply(m, op, 1, rl, rp);
	return;

probe:
	printf("LAPIS FS: op %#x argc %u (data %08x %08x reserved %#x, %d bytes)\n", op, argc, m[0], m[1], m[3], n);
	for (uint32_t a = 0; a < na && a < 4; a++) {
		char p2[96] = "";

		if (alen[a] >= 4 && arg[a][1] == 0 && arg[a][0] >= 0x20) {
			nvfs_path(arg[a], alen[a], p2, sizeof(p2));
		}
		printf("LAPIS FS:   arg %u len %u: %08x %08x %08x %08x %s\n", a, alen[a], alen[a] > 0 ? ((const uint32_t *)arg[a])[0] : 0,
		    alen[a] > 4 ? ((const uint32_t *)arg[a])[1] : 0, alen[a] > 8 ? ((const uint32_t *)arg[a])[2] : 0,
		    alen[a] > 12 ? ((const uint32_t *)arg[a])[3] : 0, p2);
	}
	ret = FS_FILE_NOT_FOUND;
	rl[0] = 4;
	rp[0] = &ret;
	fs_reply(m, op, 1, rl, rp);
	printf("LAPIS FS: reply -9 (not found)\n");
#undef I32
}

/* k216: boot, wait for the modem's query, answer it as Android does, watch */
/* k336: called from modem_power_cycle_and_boot with the modem off: Android's drv3_hw_reset_v1 (k298's steps) */
static void
md_dp_reset_while_off(void)
{
	volatile uint32_t *ifr = reg_map(0x10001000), *icfg = reg_map(0x1020e000), *cc = ccif_clocks_and_map();
	uint32_t pend = cc[4];

	cc[0x14 / 4] = pend;            /* the old run's CCIF channels acknowledged: the handshake waits for a fresh one */
	printf("LAPIS MODEM RESTART: CCIF RCHNUM %#x acknowledged -> %#x\n", pend, cc[4]);
	if (dp_pd_ul == NULL) {
		printf("LAPIS MODEM RESTART: DPMAIF never started: no reset\n");
		return;
	}
	ifr[0x208 / 4] &= ~(1u << 15);
	delay(500);
	icfg[0xf50 / 4] = 1u << 22;
	delay(500);
	ifr[0x130 / 4] = 1u;
	delay(500);
	ifr[0x134 / 4] = 1u;
	delay(500);
	icfg[0xf54 / 4] = 1u << 22;
	delay(500);
	printf("LAPIS MODEM RESTART: DPMAIF reset with the modem off: infra_ao+0x208 %#x, UL ch0 %#x ch1 %#x, ARB0 %#x, UL dbg %#x\n",
	    ifr[0x208 / 4], DPR(dp_ul_sram, 0xe0), DPR(dp_ul_sram, 0xe4), DPR(dp_ao_ul, 0x1c), DPR(dp_pd_ul, 0x88));
}

/* k336: before the bring-up runs again: en1 down, DPMAIF stopped, every step's state back to a fresh boot's */
static void
md_restart_prepare(void)
{
	md_restarts++;
	md_restarting = 1;
	printf("LAPIS MODEM RESTART: %u of %u: TX %llu RX %llu, drops tx %llu rx %llu\n", md_restarts, md_restart_max,
	    dp_cell_tx, dp_cell_rx, dp_cell_tx_drop, dp_cell_rx_drop);
	dp_cell = 0;
	dp_on = 0;
	delay(50000);                   /* a send or a PIT read in progress ends */
	lapis_cell_session(false, 0, 0, 0, 0, 0, 1500);
	if (dp_ao_ul != NULL) {
		DPW(dp_ao_ul, 0x1c, DPR(dp_ao_ul, 0x1c) & ~0xf0fu);
		for (int i = 0; i < 100 && !(DPR(dp_pd_ul, 0x88) & (1u << 11)); i++) {
			delay(100);
		}
		printf("LAPIS MODEM RESTART: arbitration off: UL dbg %#x\n", DPR(dp_pd_ul, 0x88));
	}
	/* DPMAIF software state */
	dp_have_ip = 0;
	memset(dp_ip, 0, sizeof(dp_ip));
	dp_pit_rd = 0;
	dp_pit_seq = 0;
	dp_pit_seq_same_rd = 0;
	dp_pit_seq_polls = 0;
	dp_drb_wr = 0;
	dp_txq = 0;
	memset(dp_wr_q, 0, sizeof(dp_wr_q));
	dp_txq_move = 0;
	dp_ul_reset = 0;
	dp_last_wr = ~0u;
	dp_last_ul = ~0u;
	dp_tx_t = -1;
	dp_pdn_cycle = 0;
	dp_map_if = 0xff;
	dp_map_q = 0xff;
	/* the modem loop's state */
	modem_booted = 0;
	modem_eind = 0;
	sched_shift = 0;
	modem_quiet = 0;
	at_busy = 0;
	at_loud = 0;
	at_ring_seen = at_clcc_ring = at_clcc_pending = at_no_call = at_no_carrier = 0;
	data_q = data_off ? DATA_STEPS : 0;
	data_retry_t = 0;
	data_retries = 0;
	mipc_want_tx = 0;
	mipc_got_cnf = 0;
	mipc_result = -1;
	net_bars = -1;
	net_act = -1;
	net_csq = 99;
	net_oper[0] = 0;
	cell_state = -1;
	md_seqs_reset();
}

static void
modem_boot_and_answer(void)
{
	volatile uint32_t *ccif, *sram, *rt;
	uint32_t rch = 0, busy, start, last_r, last_b = ~0u, last_s = ~0u;
	clock_sec_t sec;
	clock_usec_t usec;
	uint64_t cnt;
	int t, dumps = 0, exrec_at = -1, restart, boot_tries = 0;

	dvfsrc_start_as_android();
again:
	restart = 0;
	dumps = 0;
	exrec_at = -1;
	if (modem_dpmaif) {
		printf("LAPIS DPMAIF: k279: not started at boot; set up once the PDN is up\n");
	}
	modem_power_cycle_and_boot_quick();
	if (!modem_booted && md_restarting && boot_tries < 3) {
		/* k338: k337's 3rd restart: status 0x5443000c, the modem never booted: power it off and on again */
		boot_tries++;
		printf("LAPIS MODEM RESTART: the modem did not boot again: power cycle %d of 3 more\n", boot_tries);
		delay_for_interval(2, NSEC_PER_SEC);
		goto again;
	}
	boot_tries = 0;
	md_restarting = 0;
	if (!modem_booted) {
		printf("LAPIS HS: modem did not boot: no reply\n");
		return;
	}
	ccif = ccif_clocks_and_map();
	sram = ccif + 0x40;
	for (t = 0; t < 300 && !((rch = ccif[4]) & 0x8000); t++) {
		delay_for_interval(10, NSEC_PER_MSEC);
	}
	printf("LAPIS HS: RCHNUM %#x after %d0 ms; query header %08x %08x %08x %08x head %#x tail %#x\n", rch, t,
	    sram[0], sram[1], sram[2], sram[3], sram[4], sram[0x54 / 4]);
	if (!(rch & 0x8000) || sram[3] != LAPIS_MD_INIT_CHK_ID || sram[4] != 0x49434343U || sram[0x54 / 4] != 0x49434343U) {
		printf("LAPIS HS: no runtime-data query as k215 saw it: no reply\n");
		return;
	}
	/* the AP runtime data into SMEM */
	rt = reg_map(0x8c01e800);
	for (int i = 0; i < 0x800 / 4; i++) {
		rt[i] = 0;
	}
	cnt = mach_absolute_time();
	clock_get_calendar_microtime(&sec, &usec);
	for (int i = 0; i < LAPIS_AP_RT_WORDS; i++) {
		uint32_t v = lapis_ap_rt[i];
		switch (i) {
		case 0x80 / 4: v = (uint32_t)(cnt * 2654435761ULL) ^ (uint32_t)usec; break;     /* RANDOM_SEED_NUM */
		case 0xe0 / 4: v = (uint32_t)sec; break;                                         /* CLIB time: tv_sec */
		case 0xe4 / 4: v = (uint32_t)((uint64_t)sec >> 32); break;
		case 0xf0 / 4: v = (uint32_t)usec; break;                                        /* usec */
		case 0xf8 / 4: v = (uint32_t)cnt; break;                                         /* system counter */
		case 0xfc / 4: v = (uint32_t)(cnt >> 32); break;
		default: break;
		}
		rt[i] = v;
	}
	printf("LAPIS HS: AP runtime data written at 0x8c01e800 (%d words; first %#x, last %#x)\n", LAPIS_AP_RT_WORDS, rt[0],
	    rt[LAPIS_AP_RT_WORDS - 1]);
	/* up_header + ap_query_md_feature_v2_1 into the CCIF SRAM */
	sram[0xf0 / 4] = 0;
	sram[0xf4 / 4] = 0x9c + 16;
	sram[0xf8 / 4] = 1;
	sram[0xfc / 4] = LAPIS_MD_INIT_CHK_ID;
	for (int o = 0x100; o < 0x19c; o += 4) {
		sram[o / 4] = 0;
	}
	sram[0x100 / 4] = 0x43434349U;
	sram[0x104 / 4] = 0x1000;              /* feature_set[1]: support_mask 0, version 1 */
	sram[0x144 / 4] = 2;                   /* share_memory_support = MULTI_MD_MPU_SUPPORT */
	sram[0x148 / 4] = 0x4001e800;
	sram[0x14c / 4] = 0x800;
	sram[0x150 / 4] = 0x4001f000;
	sram[0x154 / 4] = 0x800;
	sram[0x158 / 4] = 0x40000000;
	sram[0x15c / 4] = 0x126000;
	sram[0x160 / 4] = 0x48000000;
	sram[0x164 / 4] = 0x2560000;
	sram[0x198 / 4] = 0x43434349U;
	ccif[0x14 / 4] = 0x8000;               /* ACK the query */
	busy = ccif[1];
	if (busy & 0x8000) {
		printf("LAPIS HS: H2D_SRAM busy (%#x): not sent\n", busy);
		return;
	}
	ccif[1] = 0x8000;
	ccif[3] = 15;
	printf("LAPIS HS: reply sent: RCHNUM %#x BUSY %#x START %#x\n", ccif[4], ccif[1], ccif[2]);
	arb_watch("HS1 reply sent", 1);
	last_r = ~0u;
	if (modem_serve && rings == NULL) {
		rings = (volatile uint32_t *)ml_io_map(0x8c043000, 0xb5000);
	}
	for (t = 0; modem_normal || t <= (modem_call ? 18000 : modem_radio ? 12000 : 6000); t++) {
		rch = ccif[4]; busy = ccif[1]; start = ccif[2];
		if (md_ee_want == 1 && md_ee_state == 0) {
			md_ee_want = 2;
			if (busy & (1u << 21)) {
				printf("LAPIS EE: k344: channel 21 busy (%#x): no assert\n", busy);
			} else {
				exrec_full = 1;
				dump_exception_area("before the forced assert");
				exrec_full = 0;
				ccif[1] = 1u << 21;
				ccif[3] = 21;
				md_ee_state = 1;
				md_ee_t0 = t;
				printf("LAPIS EE: k344: forced assert sent (AP_MD_SEQ_ERROR, channel 21) at +%d0 ms; RCHNUM %#x BUSY %#x\n",
				    t, ccif[4], ccif[1]);
			}
		}
		if (md_ee_state > 0) {
			static uint32_t ee_last = ~0u;
			uint32_t ex = rch & 0xf0000u;

			if (rch != ee_last) {
				printf("LAPIS EE: +%d0 ms after the assert: RCHNUM %#x BUSY %#x START %#x\n", t - md_ee_t0, rch, busy, start);
				ee_last = rch;
			}
			if (md_ee_state == 1 && (ex & (1u << 16))) {
				ccif[0x14 / 4] = 1u << 16;
				dump_exception_area("at D2H_EXCEPTION_INIT");
				if (!(ccif[1] & (1u << 16))) {
					ccif[1] = 1u << 16;
					ccif[3] = 16;
				}
				printf("LAPIS EE: k344: EXCEPTION_INIT -> H2D_EXCEPTION_ACK sent\n");
				md_ee_state = 2;
			}
			if (md_ee_state == 2 && (ex & (1u << 17))) {
				ccif[0x14 / 4] = 1u << 17;
				printf("LAPIS EE: k344: EXCEPTION_INIT_DONE\n");
				md_ee_state = 3;
				md_ee_t = t + 100;
			}
			if (md_ee_state == 3 && t >= md_ee_t) {
				exrec_full = 1;
				dump_exception_area("1 s after EXCEPTION_INIT_DONE");
				exrec_full = 0;
				md_ee_state = 4;
			}
			if (md_ee_state == 4 && (ex & (1u << 18))) {
				ccif[0x14 / 4] = 1u << 18;
				printf("LAPIS EE: k344: EXCEPTION_CLEARQ_DONE: CLEARQ_ACK in 2 s\n");
				md_ee_state = 5;
				md_ee_t = t + 200;
			}
			if (md_ee_state == 5 && t >= md_ee_t) {
				if (!(ccif[1] & (1u << 17))) {
					ccif[1] = 1u << 17;
					ccif[3] = 17;
				}
				printf("LAPIS EE: k344: H2D_EXCEPTION_CLEARQ_ACK sent\n");
				md_ee_state = 6;
			}
			if (md_ee_state == 6 && (ex & (1u << 19))) {
				ccif[0x14 / 4] = 1u << 19;
				dump_exception_area("at EXCEPTION_ALLQ_RESET");
				md_ee_state = 7;
			}
			if (md_ee_state < 8 && t - md_ee_t0 == 1500) {
				exrec_full = 1;
				dump_exception_area("15 s after the forced assert");
				exrec_full = 0;
				md_ee_state = 8;
			}
		}
		if (md_restart_want == 1 && modem_normal && cell_state == -1 && !cell_dial_pending && !at_busy) {
			md_restart_want = 0;
			restart = 1;
			printf("LAPIS MODEM RESTART: requested at +%d0 ms (no call on)\n", t);
			break;
		}
		/*
		 * k319: the radio schedule (SIM commands at 30 s, radio on at 40 s, data at 60 s) moved up to 2 s after the
		 * modem's "+EIND: 128" (AT ready; k318 saw it ~15 s before the 30 s mark). lapismodem_fast=0: the old times.
		 */
		if (modem_eind == 1) {
			modem_eind = 2;
			if (modem_fast && t + 200 < 3000) {
				sched_shift = 3000 - (t + 200);
				printf("LAPIS CALL: k319: modem AT ready at %d.%02d s: radio schedule %d s earlier\n", t / 100, t % 100,
				    sched_shift / 100);
			}
		}
		int tt = t + sched_shift;
		if (modem_dpprobe && (t == 0 || t == 3000 || t == 7000)) {
			volatile uint32_t *ifr = reg_map(0x10001000), *top = reg_map(0x10000000);
			uint32_t cg3 = ifr[0xc8 / 4], cg4 = ifr[0xe8 / 4], cfg11 = top[0xc0 / 4];

			printf("LAPIS DPMAIF: +%d0 ms: CG3 sta %#x (dpmaif_main %s), CG4 sta %#x (dpmaif_26m %s), CLK_CFG_11 %#x"
			    " (mux sel %u, pdn %u)\n", t, cg3, (cg3 >> 26) & 1 ? "GATED" : "on", cg4, (cg4 >> 17) & 1 ? "GATED" : "on",
			    cfg11, (cfg11 >> 16) & 7, (cfg11 >> 23) & 1);
		}
		if (modem_serve && (rch & 0x7fff)) {
			serve_queues(ccif, rch);
			rch = ccif[4];
		}
		if (modem_serve && modem_normal && t > 4500 && t % 100 == 50) {
			ring_watch(5);
		}
		at_t = t;
		if (!dp_on) {
			char w[32];

			snprintf(w, sizeof(w), "HS loop +%d0 ms", t);
			arb_watch(w, t % 1000 == 0);
		}
		dp_poll(t);
		if (at_busy && t - at_busy_t > 800) {
			printf("LAPIS AT: no final result in 8 s: the next command goes anyway\n");
			at_busy = 0;
		}
		if (rch != last_r || busy != last_b || start != last_s) {
			if (!modem_quiet) printf("LAPIS HS: +%d0 ms: RCHNUM %#x BUSY %#x START %#x\n", t, rch, busy, start);
			if (rch != last_r && rch != 0 && dumps < 6) {
				printf("LAPIS HS: SRAM +000: %08x %08x %08x %08x %08x %08x %08x %08x\n", sram[0], sram[1], sram[2], sram[3],
				    sram[4], sram[5], sram[6], sram[7]);
				dumps++;
			}
			if (modem_rings && !modem_serve && rch != last_r) {
				for (int q = 0; q < 15; q++) {
					if (((rch & ~(last_r == ~0u ? 0 : last_r)) >> q) & 1) {
						say_rx_ring(q);
					}
				}
			}
			if (modem_read_exrec == 1 && (rch & 0x10000)) {
				modem_read_exrec = 2;
				exrec_at = t + 500;
			}
			last_r = rch; last_b = busy; last_s = start;
		}
		if (modem_at && modem_serve) {
			static const char *const at_cmds[] = { "AT\r", "AT+CGMR\r", "AT+CFUN?\r", "AT+CPIN?\r" };
			static const char *const sim_cmds[] = { "AT+CMEE=1\r", "AT+CPIN?\r", "AT+ESIMS?\r", "AT+EUSIM?\r",
				                                "AT+ESLOTSINFO?\r", "AT+CFUN?\r" };

			static const char *const sim2_cmds[] = { "AT+CMEE=1\r", "AT+ESIMPOWER?\r", "AT+EBOOT?\r", "AT+ESIMTRAY?\r",
				                                 "AT+ESIMEXIST?\r", "AT+ESIMMAP?\r", "AT+EFUN?\r", "AT+CPIN?\r" };

			static const char *const sim3_cmds[] = { "AT+CMEE=1\r", "AT+EFUN=0\r", "AT+ESIMPOWER?\r", "AT+ESIMS?\r",
				                                 "AT+ESIMEXIST?\r", "AT+CPIN?\r", "AT+EFUN?\r", "AT+CFUN?\r" };

			static const char *const reg_cmds[] = { "AT+CREG?\r", "AT+CEREG?\r", "AT+C5GREG?\r", "AT+COPS?\r",
				                                "AT+CSQ\r", "AT+CESQ\r", "AT+EFUN?\r" };

			static const char *const call_cmds[] = { "AT+CLCC\r", "AT+CREG?\r", "AT+CEREG?\r", "AT+CSQ\r" };
			static int call_answer_t = -1, call_hangup_t = -1;

			if (modem_normal) {
				/*
				 * k253: a normal call. The radio stays on; each second AT+CLCC. A ringing call is answered after
				 * 2 s (no answer button yet) with the call audio (PCM_0 master, Android's two mic channels). The call
				 * lasts until the other side hangs up (CLCC lists no call, or NO CARRIER); a safety ATH after 60 min.
				 */
				static int ans_t = -1, end_t = -1, calls, ring_t = -1, ring_block_t;

				/*
				 * k310: where is the earpiece buzz? 10-20 s after the answer the modem's sound is cut from the amps
				 * (mode 3: mic channel 2 on, speakers' feed off), then back. Buzz gone in that silence = it is in the
				 * call signal; buzz still there = the amp / its I2S feed itself. lapisbuzz_test=0: off.
				 */
				if (buzz_test && ans_t > 0 && end_t < 0 && lapis_call_audio) {
					int want = (t >= ans_t + 1000 && t < ans_t + 2000) ? 3 : call_echo_mode(calls);

					if (lapis_call_mode != want) {
						lapis_call_mode = want;
						printf("LAPIS CALL: k310: %d s after the answer: the modem's sound to the earpiece %s\n",
						    (t - ans_t) / 100, want == 3 ? "CUT (10 s of silence)" : "back");
					}
				}
				if (tt >= 3000 && tt <= 3400 && (tt - 3000) % 200 == 0) {
					send_at(sim3_cmds[(tt - 3000) / 200]);       /* CMEE=1, EFUN=0, ESIMPOWER? */
				} else if (ims_on && ims_q == 0 && (tt == 3350 || tt == 3380)) {
					mipc_open(tt == 3350 ? 0 : 1);  /* k366 */
				} else if (ims_on && ims_q == 0 && (tt == 3384 || tt == 3388 || tt == 3392 || tt == 3396 ||
				    tt == 3404)) {
					static const uint16_t inds[] = { 0x4a01, 0x4a03, 0x4a05, 0x4a06, 0x4a07 };

					mipc_register_ind(inds[tt == 3404 ? 4 : (tt - 3384) / 4]);      /* k372 */
				} else if (ims_on && ims_q == 0 && tt == 3440) {
					mipc_ims_features();    /* k371 */
				} else if (ims_on && ims_q == 0 && (tt == 3410 || tt == 3430)) {
					/* k365: the modem's IPsec SPI requests to us, and the APN profiles marked ready */
					if (tt == 3410) {
						mipc_register_cmd(0x8305);
					} else {
						mipc_profile_status();
					}
				} else if (ims_on && ims_q == 0 && (tt == 3450 || tt == 3500 || tt == 3550 || tt == 3630 || tt == 3660 ||
				    tt == 3730 || tt == 3760)) {
					/* k364: VoLTE config and the ims APN before the radio is on (see ims_act_tx) */
					static const char *const pre[] = { "AT+CIREG=2\r", "AT+EIAREG=1\r", "AT+EIMSCFG=1,1,0,0,1,1\r",
					    "AT+EAPNLOCK=1\r", "AT+EAPNSET=\"ims\",1,\"\",\"\"\r",
					    "AT+EAPNSET=\"ims\",2,\"type=ims;protocol=IPV4V6;roaming_protocol=IPV4V6;authtype=0;carrier_enabled=1;"
					    "max_conns=0;max_conns_time=0;wait_time=0;bearer_bitmask=0;inactive_timer=0\"\r", "AT+EAPNLOCK=0\r" };
					int i = tt == 3450 ? 0 : tt == 3500 ? 1 : tt == 3550 ? 2 : tt == 3630 ? 3 : tt == 3660 ? 4 : tt == 3730 ? 5 : 6;

					if (i == 0) {
						printf("LAPIS IMS: k364: VoLTE config + the ims APN before the radio is on\n");
					}
					at_loud = 1;
					send_at(pre[i]);
					if (i == 6) {
						ims_pre_done = 1;
						at_loud = 0;
					}
				} else if (tt == 3600) {
					send_at("AT+CRC=1\r");
				} else if (tt == 3700) {
					send_at("AT+CLIP=0\r");
				} else if (tt == 3800) {
					send_at("AT+ECPI=4294967295\r");
				} else if (tt == 3900) {
					send_at("AT+CPIN?\r");
				} else if (tt == 3950) {
					send_at("AT+COPS=3,0\r");      /* k290: +COPS? names the operator (long alphanumeric) */
				} else if (tt == 4000) {
					send_at("AT+EFUN=1\r");
					printf("LAPIS CALL: radio on; call the phone any time (calls are answered after 2 s)\n");
				} else if (tt == 4200 && modem_no_sleep) {
					/*
					 * k316: every UL send finds the modem's side asleep (UL status 0x8421: MD not ready + MD power not
					 * ready, k274-k315) and only our ARB0 write pushes it on; the stalls come at weak signal / 5G<->LTE
					 * changes, when the modem sleeps deeper. MediaTek's AT+ESLP=0 keeps it from sleeping: if the stalls
					 * go, the cause is the modem's wake-up on UL data, not our DRBs.
					 */
					send_at("AT+ESLP=0\r");
					printf("LAPIS CALL: k316: modem sleep off (AT+ESLP=0)\n");
				} else if (tt == 4400) {
					modem_quiet = 1;
					printf("LAPIS CALL: quiet now: only call events are said\n");
				} else if (tt > 4500 && cell_dial_pending && ans_t < 0) {
					/* k257: the Phone app's number: dial it, the call audio on as for an answered call */
					char cmd[48];

					cell_dial_pending = 0;
					snprintf(cmd, sizeof(cmd), "ATD%s;\r", cell_dial_number);
					memset(cell_dial_number, 0, sizeof(cell_dial_number));
					lapis_call_mode = call_echo_mode(calls + 1);
					lapis_ear_gain = call_ear_gain(calls + 1);
					sph_rate_now = call_sph_rate(calls + 1);
					lapis_call_audio = 1;
					at_quiet_send = 1;
					send_at(cmd);
					memset(cmd, 0, sizeof(cmd));
					ans_t = t;
					cell_mute = 0;
					lapis_call_speaker = 0;
					call_dl_gain_sent = 1;
					call_ul_gain_sent = 1;
					sph_param_spk = -1;
					cell_state = 2;
					at_no_call = at_no_carrier = 0;
					printf("LAPIS CALL: call %d: dialing from the Phone app, audio on\n", ++calls);
				} else if (cell_hangup_pending && ans_t > 0 && end_t < 0) {
					cell_hangup_pending = 0;
					printf("LAPIS CALL: call %d: hung up from iOS after %d s\n", calls, (t - ans_t) / 100);
					if (modem_sph) {
						send_sph_mailbox(0x2f21, 0, 0);
					}
					end_t = t;
				} else if (cell_hangup_pending && ans_t < 0 && ring_t > 0) {
					/* k258: declined on the incoming-call screen */
					cell_hangup_pending = 0;
					send_at("ATH\r");
					printf("LAPIS CALL: call %d: declined from iOS\n", calls);
					ring_t = -1;
					ring_block_t = t + 400;
					at_ring_seen = at_no_call = at_no_carrier = 0;
					cell_state = -1;
				} else if (cell_hangup_pending && ans_t < 0) {
					cell_hangup_pending = 0;
				} else if (t > 4500 && at_ring_seen && ans_t < 0 && ring_t < 0 && t < ring_block_t) {
					at_ring_seen = 0;       /* k258: the declined call still listed a moment */
				} else if (t > 4500 && at_ring_seen && ans_t < 0 && ring_t < 0) {
					ring_t = t;
					cell_answer_pending = 0;
					at_no_call = at_no_carrier = 0;
					if (cell_ui == 1) {     /* k260: 2/3 = the screens being tried, not there yet */
						printf("LAPIS CALL: call %d: RING at %d s, waiting for the answer on the screen\n", ++calls, t / 100);
					} else {
						ans_t = t + 200;
						printf("LAPIS CALL: call %d: RING at %d s, answering in 2 s\n", ++calls, t / 100);
					}
				} else if (ring_t > 0 && ans_t < 0 && cell_answer_pending) {
					cell_answer_pending = 0;
					ans_t = t + 1;
					printf("LAPIS CALL: call %d: answered on the screen\n", calls);
				} else if (ring_t > 0 && ans_t < 0 && t > ring_t + 200 && (at_no_call || at_no_carrier)) {
					printf("LAPIS CALL: call %d: the caller gave up after %d s\n", calls, (t - ring_t) / 100);
					ring_t = -1;
					at_ring_seen = at_no_call = at_no_carrier = 0;
					cell_state = -1;
				} else if (t == ans_t) {
					cell_mute = 0;
					lapis_call_speaker = 0;
					call_dl_gain_sent = 1;
					call_ul_gain_sent = 1;
					sph_param_spk = -1;
					lapis_call_mode = call_echo_mode(calls);
					lapis_ear_gain = call_ear_gain(calls);
					sph_rate_now = call_sph_rate(calls);
					lapis_call_audio = 1;
					send_at("ATA\r");
					at_no_call = at_no_carrier = 0;
					printf("LAPIS CALL: call %d answered, audio on\n", calls);
				} else if (modem_sph && ans_t > 0 && end_t < 0 && t == ans_t + 50) {
					send_sph_on();
				} else if (ans_t > 0 && end_t < 0 && t > ans_t + 300 &&
				    (at_no_call || at_no_carrier || t >= ans_t + 360000)) {
					printf("LAPIS CALL: call %d over after %d s (%s)\n", calls, (t - ans_t) / 100,
					    at_no_carrier ? "NO CARRIER" : at_no_call ? "no call listed" : "60 min limit");
					if (modem_sph) {
						send_sph_mailbox(0x2f21, 0, 0);
					}
					end_t = t;
				} else if (end_t > 0 && t == end_t + 100) {
					/*
					 * k265: k263's and k264's lost hang-ups were the AT port stuck, not ATH: after AT+VTS (k263, the
					 * keypad) and after AT+CHUP (k264) the modem echoed the command and then answered nothing more on
					 * the AT port (ATH never echoed; speech messages still came). k262's ATH worked (the next call
					 * dialed and CLCC listed only it). So: ATH again; AT+CLCC 1 s on, ATH once more if a call is
					 * still listed; every AT line said from the hang-up to the reset.
					 */
					lapis_call_audio = 0;
					at_no_call = 0;
					at_loud = 1;
					send_at("ATH\r");
					printf("LAPIS CALL: audio off; hanging up (ATH)\n");
				} else if (end_t > 0 && t == end_t + 150) {
					send_at("AT+CLCC\r");
				} else if (end_t > 0 && t == end_t + 200 && !at_no_call) {
					send_at("ATH\r");
					printf("LAPIS CALL: still listed after ATH: ATH again\n");
				} else if (end_t > 0 && t == end_t + 250) {
					send_at("AT+CLCC\r");
				} else if (end_t > 0 && t == end_t + 300) {
					printf("LAPIS CALL: %s; waiting for the next call\n", at_no_call ? "the call is gone" :
					    "a call is STILL LISTED (or the AT port says nothing) after ATH twice");
					at_loud = 0;
					ans_t = end_t = ring_t = -1;
					ring_block_t = t + 100;
					at_ring_seen = at_no_call = at_no_carrier = 0;
					cell_state = -1;
					cell_mute = 0;
					cell_dtmf_head = cell_dtmf_tail;
				} else if (ans_t > 0 && end_t < 0 && cell_dtmf_head != cell_dtmf_tail && !at_vtd_set && !at_busy) {
					/* k265: k263's AT+VTS left the AT port stuck (a tone with no end, +VTD 0?): 0.2 s tones */
					at_vtd_set = 1;
					at_loud = 1;
					send_at("AT+VTD=2\r");
				} else if (ans_t > 0 && end_t < 0 && cell_dtmf_head != cell_dtmf_tail && !at_busy && t % 10 == 5) {
					char vts[16];

					snprintf(vts, sizeof(vts), "AT+VTS=%c\r", cell_dtmf[cell_dtmf_head % sizeof(cell_dtmf)]);
					cell_dtmf_head++;
					at_quiet_send = 1;      /* a tone can be a digit of a PIN: not said */
					send_at(vts);
					printf("LAPIS CALL: keypad tone sent\n");
				} else if (modem_sph && ans_t > 0 && end_t < 0 && t > ans_t + 60 && t % 10 == 5 &&
				    call_dl_gain() != call_dl_gain_sent) {
					uint32_t below = 0, gen = 0;
					bool muted = false;

					call_dl_gain_sent = call_dl_gain();
					(void)hakios_audio_volume(&below, &muted, &gen);
					send_sph_mailbox(0x2f00, (uint16_t)(int16_t)call_dl_gain_sent, 0);
					printf("LAPIS CALL: level -%d.%02d dB (%s, iOS call volume %d, HAL %u.%u dB below full)\n",
					    -call_dl_gain_sent / 4, (-call_dl_gain_sent % 4) * 25, lapis_call_speaker ? "speaker" : "earpiece",
					    cell_volume, below / 8, (below % 8) * 10 / 8);
				} else if (modem_sph && call_param && ans_t > 0 && end_t < 0 && t > ans_t + 30 && t % 10 == 3 &&
				    sph_param_spk >= 0 && sph_param_spk != (lapis_call_speaker != 0)) {
					send_sph_param_update();
				} else if (modem_sph && ans_t > 0 && end_t < 0 && t > ans_t + 70 && t % 10 == 7 && call_ul_gain_sent != call_ul_db * 4) {
					/*
					 * k300: the uplink's digital gain, as Android's SpeechDriverNormal::SetUplinkGain (mailbox 0x2f01,
					 * p16 = gain in 0.25 dB). Never sent before: the mic reached the modem at ~-45 dBFS peaks (k293-k299
					 * call logs) and the far side heard a weak, noisy voice. lapiscall_ul_db=N (default 18).
					 */
					call_ul_gain_sent = call_ul_db * 4;
					send_sph_mailbox(0x2f01, (uint16_t)(int16_t)call_ul_gain_sent, 0);
					printf("LAPIS CALL: k300: uplink gain %+d dB sent\n", call_ul_db);
				} else if (dp_pdn_cycle == 1 && t >= 6000 && ans_t < 0 && ring_t < 0 && !at_busy) {
					dp_pdn_cycles++;
					dp_pdn_cycle = 2;
					dp_pdn_t = t;
					mipc_deact_call();
				} else if (inet_lost && dp_pdn_cycle == 0 && data_q >= DATA_STEPS && !data_off && inet_back_n < 30) {
					/* k377: the PDN is already down: straight to k314's "on again" step */
					inet_lost = 0;
					inet_back_n++;
					dp_pdn_cycle = 2;
					dp_pdn_t = t;
					printf("LAPIS DATA: k377: data call again in 1 s (%u this boot)\n", inet_back_n);
				} else if (dp_pdn_cycle == 2 && !at_busy && t >= dp_pdn_t + 100) {
					/* k314: on again: the data steps from DATA_SET_CONFIG (step 1) */
					dp_pdn_cycle = 3;
					data_q = 1;
					data_retry_t = t;
					printf("LAPIS DPMAIF: k314: the data call on again\n");
				} else if ((tt >= 6000 || (tt >= 4300 && net_oper[0] != 0)) && t >= data_retry_t &&
				    ((ans_t < 0 && ring_t < 0) || (ims_reg == 1 && dp_pdn_cycle == 3)) && !at_busy && t % 50 == 25 && data_q < DATA_STEPS) {
					/* k319: as soon as the modem says an operator (registered), not a fixed 20 s after radio on */
					char dcmd[400];
					int r = data_cmd(data_q, dcmd, sizeof(dcmd));

					at_loud = 1;            /* k268: the data commands' answers said */
					data_q++;               /* before send: +EAPNSET (step 2's answer) is read at data_q 3 */
					if (r == 6) {
						mipc_apn_list();        /* k373: before DATA_SET_DATA_ALLOW, as Android */
					} else if (r == 5) {
						mipc_set_config();
					} else if (r == 2) {
						mipc_data_allow();
					} else if (r == 3) {
						mipc_act_call(data_apn, 0);
					} else if (r == 4) {
						if (mipc_result != 0) {
							mipc_act_call(data_apn, 1);
						}
					} else if (r > 0) {
						send_at(dcmd);
					} else if (r < 0 && data_retries < 30 && !data_off) {
						/* k296: k295 asked before the modem had the SIM's APN (registered late): ask again in 20 s */
						data_retries++;
						data_q = 0;
						data_retry_t = t + 2000;
						printf("LAPIS DATA: no APN yet: asking again in 20 s (try %u)\n", data_retries);
					} else if (r < 0) {
						data_q = DATA_STEPS;
					}
					if (data_q >= DATA_STEPS) {
						data_q_end_t = t + 300;
					}
				} else if (data_q_end_t > 0 && t >= data_q_end_t && ans_t < 0) {
					data_q_end_t = 0;
					at_loud = 0;
					printf("LAPIS DATA: queries done\n");
				} else if (ims_on && ims_q < 12 && data_q >= DATA_STEPS && data_q_end_t == 0 && net_oper[0] != 0 &&
				    ans_t < 0 && ring_t < 0 && cell_state < 0 && !at_busy && t >= ims_t && t % 50 == 40) {
					/* k361: VoLTE on (see ims_on) */
					/* k362: NULL = the ims PDN (MIPC; k363: only with lapisims=2) */
					static const char *const ims_cmds[] = { "AT+CIREG=2\r", "AT+EIAREG=1\r", "AT+EIREG=1\r",
					    "AT+EIMSCFG=1,1,0,0,1,1\r", "AT+EAPNLOCK=1\r", "AT+EAPNSET=\"ims\",1,\"\",\"\"\r",
					    "AT+EAPNSET=\"ims\",2,\"type=ims;protocol=IPV4V6;roaming_protocol=IPV4V6;authtype=0;carrier_enabled=1;"
					    "max_conns=0;max_conns_time=0;wait_time=0;bearer_bitmask=0;inactive_timer=0\"\r", "AT+EAPNLOCK=0\r",
					    NULL, "AT+CIREG?\r", "AT+CIREG?\r", "AT+CIREG?\r" };
					static const int ims_wait[] = { 100, 100, 100, 200, 100, 100, 100, 300, 1200, 1500, 3000, 0 };
					enum { IMS_N = sizeof(ims_wait) / sizeof(ims_wait[0]) };

					if (ims_q == 0 && ims_pre_done) {
						ims_q = 8;      /* k364: config and APN went in before radio on: only the checks now */
					}
					if (ims_q == 0) {
						printf("LAPIS IMS: k361: turning VoLTE on in the modem\n");
					}
					at_loud = 1;
					if (ims_cmds[ims_q] != NULL) {
						send_at(ims_cmds[ims_q]);
					} else if (ims_on == 2) {
						mipc_ims_call();
					}       /* k373: the APN list now goes with the data steps */
					ims_t = t + ims_wait[ims_q];
					ims_q++;
					if (ims_q == IMS_N) {
						at_loud = 0;
					}
				} else if (tt >= 4300 && (tt - 4300) % 100 == 0 && !at_busy) {
					int slot = (tt - 4300) / 100 % 10;

					/* k290: the status bar's signal and operator every 10 s while no call is up */
					send_at(ans_t >= 0 || ring_t >= 0 || cell_state >= 0 ? "AT+CLCC\r" :
					    slot == 3 ? "AT+CESQ\r" : (slot == 5 || (net_oper[0] == 0 && (slot & 1))) ? "AT+COPS?\r" : slot == 7 ? "AT+CSQ\r" : "AT+CLCC\r");
				}
			} else if (modem_call) {
				if (t >= 3000 && t <= 3400 && (t - 3000) % 200 == 0) {
					send_at(sim3_cmds[(t - 3000) / 200]);       /* CMEE=1, EFUN=0, ESIMPOWER? */
				} else if (t == 3600) {
					send_at("AT+CRC=1\r");
				} else if (t == 3700) {
					send_at("AT+CLIP=0\r");
				} else if (t == 3800) {
					send_at("AT+ECPI=4294967295\r");
				} else if (t == 3900) {
					send_at("AT+CPIN?\r");
				} else if (t == 4000) {
					send_at("AT+EFUN=1\r");
					printf("LAPIS CALL: radio on; call the phone now (until 172 s)\n");
				} else if (t == 17200) {
					send_at("AT+EFUN=0\r");
				} else if (t == 17500) {
					send_at("AT+EFUN?\r");
				} else if (at_ring_seen && call_answer_t < 0 && t < 16000) {
					call_answer_t = t + (at_clcc_ring ? 200 : 300);
					printf("LAPIS CALL: RING at %d.%02d s, answering in %d s\n", t / 100, t % 100, at_clcc_ring ? 2 : 3);
				} else if (t == call_answer_t) {
					if (modem_callaudio) {
						lapis_call_mode = modem_phases ? 0 : 1;
						lapis_call_audio = 1;
						printf("LAPIS CALL: audio on (speakers + microphone, AFE routes)\n");
					}
					send_at("ATA\r");
					call_hangup_t = t + (modem_phases ? 3400 : 1500);
				} else if (modem_phases && call_hangup_t > 0 && (t == call_answer_t + 900 || t == call_answer_t + 1700 ||
				    t == call_answer_t + 2500)) {
					/* k252 (modem_phases 2): no mic, then Android's two channels, the same with the speakers off, again */
					static const int k252_modes[4] = { 0, 4, 5, 4 };
					int ph = (int)((t - call_answer_t) / 800);
					lapis_call_mode = modem_phases == 2 ? k252_modes[ph] : ph;
					printf("LAPIS CALL: phase %d (mode %d) at %d s after the answer\n", ph, lapis_call_mode,
					    (t - call_answer_t) / 100);
				} else if (modem_sph && call_hangup_t > 0 && t == call_answer_t + 50) {
					send_sph_on();
				} else if (modem_sph && call_hangup_t > 0 && t == call_hangup_t - 100) {
					send_sph_mailbox(0x2f21, 0, 0);
				} else if (t == call_hangup_t) {
					if (modem_callaudio) {
						lapis_call_audio = 0;
						printf("LAPIS CALL: audio off\n");
					}
					send_at("ATH\r");
				} else if (modem_data && t >= 6000 && t <= 6800 && (t - 6000) % 200 == 0) {
					static const char *const data_cmds[] = { "AT+CGDCONT?\r", "AT+CGACT?\r", "AT+CGPADDR\r",
						                                 "AT+CGCONTRDP\r", "AT+CGDATA=?\r" };

					send_at(data_cmds[(t - 6000) / 200]);
				} else if (modem_data && (t == 12000 || t == 12200)) {
					send_at(t == 12000 ? "AT+CGACT?\r" : "AT+CGCONTRDP\r");
				} else if (at_clcc_ring && t >= 4500 && t < 17200 && (t - 4500) % 100 == 0) {
					send_at(((t - 4500) / 100) % 2 == 0 ? "AT+CLCC\r" : call_cmds[1 + ((t - 4500) / 200) % 3]);
				} else if (t >= 4500 && t < 17200 && (t - 4500) % 200 == 0) {
					send_at(call_cmds[((t - 4500) / 200) % 4]);
				}
			} else if (modem_radio) {
				if (t >= 3000 && t <= 3400 && (t - 3000) % 200 == 0) {
					send_at(sim3_cmds[(t - 3000) / 200]);       /* CMEE=1, EFUN=0, ESIMPOWER? */
				} else if (t == 3800) {
					send_at("AT+CPIN?\r");
				} else if (t == 4000) {
					send_at("AT+EFUN=1\r");
				} else if (t >= 4500 && t < 11200 && (t - 4500) % 100 == 0) {
					send_at(reg_cmds[((t - 4500) / 100) % 7]);
				} else if (t == 11200) {
					send_at("AT+EFUN=0\r");
				} else if (t == 11500) {
					send_at("AT+EFUN?\r");
				}
			} else if (modem_efun0) {
				if (t >= 3000 && t <= 4400 && (t - 3000) % 200 == 0) {
					send_at(sim3_cmds[(t - 3000) / 200]);
				} else if (t == 5000) {
					send_at("AT+ESIMS?\r");
				} else if (t == 5200) {
					send_at("AT+CPIN?\r");
				}
			} else if (modem_sim2) {
				if (t == 2990) {
					volatile uint32_t *g = (volatile uint32_t *)ml_io_map(0x10005000, 0x1000);

					printf("LAPIS SIM PINS: MODE 40-47 %08x (46: %u, 47: %u), 80-87 %08x (83: %u 84: %u 85: %u 86: %u 87: %u), "
					    "88-95 %08x (88: %u); DIN 32-63 %08x (46: %u 47: %u), 64-95 %08x (83..88: %#x)\n",
					    g[0x350 / 4], (g[0x350 / 4] >> 24) & 15, (g[0x350 / 4] >> 28) & 15, g[0x3a0 / 4],
					    (g[0x3a0 / 4] >> 12) & 15, (g[0x3a0 / 4] >> 16) & 15, (g[0x3a0 / 4] >> 20) & 15,
					    (g[0x3a0 / 4] >> 24) & 15, (g[0x3a0 / 4] >> 28) & 15, g[0x3b0 / 4], g[0x3b0 / 4] & 15,
					    g[0x210 / 4], (g[0x210 / 4] >> 14) & 1, (g[0x210 / 4] >> 15) & 1, g[0x220 / 4],
					    (g[0x220 / 4] >> 19) & 0x3f);
				}
				if (t >= 3000 && t <= 4400 && (t - 3000) % 200 == 0) {
					send_at(sim2_cmds[(t - 3000) / 200]);
				} else if (t == 5000) {
					send_at("AT+CPIN?\r");
				}
			} else if (modem_sim) {
				if (t >= 3000 && t <= 4000 && (t - 3000) % 200 == 0) {
					send_at(sim_cmds[(t - 3000) / 200]);
				} else if (t == 5000) {
					send_at("AT+CPIN?\r");
				}
			} else if (t >= 3000 && t <= 3600 && (t - 3000) % 200 == 0) {
				send_at(at_cmds[(t - 3000) / 200]);
			}
		}
		if (modem_read_exrec == 2 && t == exrec_at) {
			dump_exception_area("5 s after D2H_EXCEPTION_INIT");
			modem_read_exrec = 3;
		}
		delay_for_interval(10, NSEC_PER_MSEC);
	}
	if (restart) {
		md_restart_prepare();
		goto again;
	}
	if (modem_read_exrec) {
		dump_exception_area("at the end");
	}
	{
		volatile uint32_t *mrt = reg_map(0x8c01f000);
		struct lapis_smc_res r;

		printf("LAPIS HS: MD runtime data (0x8c01f000): %08x %08x %08x %08x %08x %08x %08x %08x\n", mrt[0], mrt[1], mrt[2],
		    mrt[3], mrt[4], mrt[5], mrt[6], mrt[7]);
		ccci_smc(LAPIS_MD_POWER_CONFIG, LAPIS_MD_BOOT_STATUS, &r);
		printf("LAPIS HS: after 60 s: boot status_0=%#llx status_1=%#llx\n", r.a1, r.a2);
	}
	printf("LAPIS HS: done\n");
}

/* k215: boot as k214, but watch the AP CCIF instead of the boot status */
static void
modem_boot_and_watch_ccif(void)
{
	volatile uint32_t *ifr = reg_map(0x10001000), *ccif;
	const uint32_t cg = (1u << 12) | (1u << 13) | (1u << 23) | (1u << 26);
	uint32_t g = ifr[0x94 / 4], con, busy, start, rch, last_r = ~0u, last_b = ~0u, last_s = ~0u;
	int dumped = 0;

	printf("LAPIS CCIF: clock gates CG1 sta %#x (ccif bits %#x set = off)\n", g, g & cg);
	/* check the boot status first, so the gates are untouched if k214's path refuses */
	modem_power_cycle_and_boot_quick();
	if (!modem_booted) {
		printf("LAPIS CCIF: modem did not boot: CCIF not looked at\n");
		return;
	}
	if (g & cg) {
		ifr[0x8c / 4] = g & cg;
		printf("LAPIS CCIF: clocks on: CG1 sta %#x\n", ifr[0x94 / 4]);
	}
	ccif = reg_map(0x10209000);
	con = ccif[0]; busy = ccif[1]; start = ccif[2]; rch = ccif[4];
	printf("LAPIS CCIF: first: CON %#x BUSY %#x START %#x TCHNUM %#x RCHNUM %#x\n", con, busy, start, ccif[3], rch);
	for (int t = 0; t <= 6000; t++) {
		busy = ccif[1]; start = ccif[2]; rch = ccif[4];
		if (rch != last_r || busy != last_b || start != last_s) {
			printf("LAPIS CCIF: +%d0 ms: RCHNUM %#x BUSY %#x START %#x\n", t, rch, busy, start);
			last_r = rch; last_b = busy; last_s = start;
			if (rch != 0 && !dumped) {
				ccif_dump_sram(ccif, "at the first RCHNUM");
				dumped = 1;
			}
		}
		delay_for_interval(10, NSEC_PER_MSEC);
	}
	ccif_dump_sram(ccif, "after 60 s");
	{
		struct lapis_smc_res r;
		ccci_smc(LAPIS_MD_POWER_CONFIG, LAPIS_MD_BOOT_STATUS, &r);
		printf("LAPIS CCIF: after 60 s: boot status_0=%#llx status_1=%#llx\n", r.a1, r.a2);
	}
	printf("LAPIS CCIF: done\n");
}

static void
modem_state_thread(void *arg, wait_result_t wr)
{
	(void)wr;
	if (arg == (void *)45) {
		modem_dpmaif = 1;
		arg = (void *)44;
	}
	if (arg == (void *)44) {
		arg = (void *)43;       /* k258: the same; the call screens decide by hw.cell.ui */
	}
	if (arg == (void *)43) {
		arg = (void *)42;       /* k257: + hw.cell (calls from the Phone app); the sysctls are always there */
	}
	if (arg == (void *)42) {
		modem_normal = 1;
		arg = (void *)41;
	}
	if (arg == (void *)41) {
		modem_phases = 2;
		arg = (void *)40;
	}
	if (arg == (void *)40) {
		if (!modem_phases) {
			modem_phases = 1;
		}
		arg = (void *)39;
	}
	if (arg == (void *)39) {
		arg = (void *)38;
	}
	if (arg == (void *)38) {
		modem_callaudio = 1;
		arg = (void *)37;
	}
	if (arg == (void *)37) {
		arg = (void *)36;
	}
	if (arg == (void *)36) {
		modem_dpprobe = 1;
		arg = (void *)35;
	}
	if (arg == (void *)35) {
		modem_data = 1;
		arg = (void *)34;
	}
	if (arg == (void *)34) {
		modem_sph = 1;
		arg = (void *)33;
	}
	if (arg == (void *)33) {
		at_clcc_ring = 1;
		arg = (void *)32;
	}
	if (arg == (void *)32) {
		modem_call = 1;
		arg = (void *)31;
	}
	if (arg == (void *)31) {
		modem_radio = 1;
		arg = (void *)30;
	}
	if (arg == (void *)30) {
		modem_ovl512 = 1;
		arg = (void *)29;
	}
	if (arg == (void *)29) {
		modem_efun0 = 1;
		arg = (void *)28;
	}
	if (arg == (void *)28) {
		modem_sim2 = 1;
		arg = (void *)27;
	}
	if (arg == (void *)27) {
		modem_gpionum = 1;
		arg = (void *)26;
	}
	if (arg == (void *)26) {
		modem_sim = 1;
		arg = (void *)25;
	}
	if (arg == (void *)25) {
		modem_at = 1;
		arg = (void *)24;
	}
	if (arg == (void *)24) {
		modem_fs_noassert = 1;
		arg = (void *)23;
	}
	if (arg == (void *)23) {
		modem_fs_split = 1;
		arg = (void *)22;
	}
	if (arg == (void *)22) {
		modem_fs_join = 1;
		arg = (void *)21;
	}
	if (arg == (void *)21) {
		modem_fs_ex = 1;
		arg = (void *)20;
	}
	if (arg == (void *)20) {
		modem_fs_opmark = 1;
		arg = (void *)19;
	}
	if (arg == (void *)19) {
		modem_fs_saylog = 1;
		arg = (void *)18;
	}
	if (arg == (void *)18) {
		modem_nvcache_clear = 1;
		arg = (void *)17;
	}
	if (arg == (void *)17) {
		arg = (void *)16;
	}
	if (arg == (void *)16) {
		modem_fs_cmpt = 1;
		arg = (void *)15;
	}
	if (arg == (void *)15) {
		modem_fs_restore = 1;
		arg = (void *)14;
	}
	if (arg == (void *)14) {
		modem_fs_serve = 1;
		arg = (void *)13;
	}
	if (arg == (void *)13) {
		modem_fs_probe = 1;
		arg = (void *)12;
	}
	if (arg == (void *)12) {
		arg = (void *)11;
	}
	if (arg == (void *)11) {
		modem_amms_copy = 1;
		arg = (void *)10;
	}
	if (arg == (void *)10) {
		modem_read_exrec = 1;
		modem_rings = 1;
		modem_serve = 1;
		modem_band_gpio = 1;
		modem_amms = 1;
		modem_boot_and_answer();
		return;
	}
	if (arg == (void *)9) {
		modem_read_exrec = 1;
		modem_rings = 1;
		modem_serve = 1;
		modem_band_gpio = 1;
		modem_boot_and_answer();
		return;
	}
	if (arg == (void *)8) {
		modem_read_exrec = 1;
		modem_rings = 1;
		modem_serve = 1;
		modem_boot_and_answer();
		return;
	}
	if (arg == (void *)7) {
		modem_read_exrec = 1;
		modem_rings = 1;
		modem_boot_and_answer();
		return;
	}
	if (arg == (void *)6) {
		modem_read_exrec = 1;
		modem_boot_and_answer();
		return;
	}
	if (arg == (void *)5) {
		modem_boot_and_answer();
		return;
	}
	if (arg == (void *)4) {
		modem_boot_and_watch_ccif();
		return;
	}
	if (arg == (void *)3) {
		modem_power_cycle_and_boot();
		return;
	}
	if (arg != NULL) {
		modem_boot_thread();
		return;
	}
	for (int round = 1; round <= 2; round++) {
		delay_for_interval(20, NSEC_PER_SEC);
		printf("LAPIS MODEM STATE: round %d (%d s): ATF questions only, nothing changed\n", round, round * 20);
		ask("MD_CHECK_DONE (0 = BROM pass)", LAPIS_MD_CHECK_DONE);
		ask("MD_CHECK_FLAG", LAPIS_MD_CHECK_FLAG);
		ask("MD_BOOT_STATUS (status 0x544300f1 expected once booted)", LAPIS_MD_BOOT_STATUS);
	}
	printf("LAPIS MODEM STATE: done\n");
}

void
hakios_lapis_modem_state_init(void)
{
	int enabled = 0;
	thread_t thread;

	if (!PE_parse_boot_argn("lapismodem_state", &enabled, sizeof(enabled)) || !enabled) {
		return;
	}
	(void)PE_parse_boot_argn("lapiscall_rcv_db", &call_rcv_db, sizeof(call_rcv_db));
	(void)PE_parse_boot_argn("lapiscall_ul_db", &call_ul_db, sizeof(call_ul_db));
	(void)PE_parse_boot_argn("lapisdp_reset", &dp_hw_reset_max, sizeof(dp_hw_reset_max));
	(void)PE_parse_boot_argn("lapisdp_pdn", &dp_pdn_max, sizeof(dp_pdn_max));
	(void)PE_parse_boot_argn("lapisdp_kick", &dp_kick_mask, sizeof(dp_kick_mask));
	(void)PE_parse_boot_argn("lapisims", &ims_on, sizeof(ims_on));
	(void)PE_parse_boot_argn("lapisdp_pwrmask", &dp_pwr_mask, sizeof(dp_pwr_mask));
	(void)PE_parse_boot_argn("lapisdp_blkclk", &dp_blk_clk, sizeof(dp_blk_clk));
	(void)PE_parse_boot_argn("lapisdp_pitseq", &dp_pit_seq_on, sizeof(dp_pit_seq_on));
	(void)PE_parse_boot_argn("lapisdp_ackq", &dp_ack_q, sizeof(dp_ack_q));
	(void)PE_parse_boot_argn("lapisdp_arbidle", &dp_arb_idle, sizeof(dp_arb_idle));
	(void)PE_parse_boot_argn("lapisdp_ackall", &dp_ack_all, sizeof(dp_ack_all));
	(void)PE_parse_boot_argn("lapisdp_arb1", &dp_arb1, sizeof(dp_arb1));
	(void)PE_parse_boot_argn("lapisdp_blk4", &dp_blk4, sizeof(dp_blk4));
	(void)PE_parse_boot_argn("lapisdp_dvfsrc", &dp_dvfsrc, sizeof(dp_dvfsrc));
	(void)PE_parse_boot_argn("lapisdp_isr", &dp_isr, sizeof(dp_isr));
	(void)PE_parse_boot_argn("lapisdp_arb1clr", &dp_arb1_clear, sizeof(dp_arb1_clear));
	(void)PE_parse_boot_argn("lapismodem_restart", &md_restart_max, sizeof(md_restart_max));
	(void)PE_parse_boot_argn("lapismodem_mdota", &nvfs_mdota_on, sizeof(nvfs_mdota_on));    /* k341 */
	(void)PE_parse_boot_argn("lapisdp_dvfsfull", &dp_dvfs_full, sizeof(dp_dvfs_full));       /* k342 */
	(void)PE_parse_boot_argn("lapisdp_assert", &md_ee_assert, sizeof(md_ee_assert));         /* k344 */
	(void)PE_parse_boot_argn("lapisdp_arbpre", &md_arb_preboot, sizeof(md_arb_preboot));     /* k346 */
	(void)PE_parse_boot_argn("lapisdp_arbwatch", &arb_watch_on, sizeof(arb_watch_on));       /* k347 */
	(void)PE_parse_boot_argn("lapismodem_fast", &modem_fast, sizeof(modem_fast));
	{
		int sl = 0;

		if (PE_parse_boot_argn("lapismodem_sleep", &sl, sizeof(sl))) {
			modem_no_sleep = sl == 0;       /* k318: lapismodem_sleep=0 sends AT+ESLP=0 (k316/k317); default: sleeps */
		}
	}
	(void)PE_parse_boot_argn("lapiscall_enh", &call_enh, sizeof(call_enh));
	(void)PE_parse_boot_argn("lapiscall_param", &call_param, sizeof(call_param));
	(void)PE_parse_boot_argn("lapiscall_echo", &call_echo_fixed, sizeof(call_echo_fixed));
	(void)PE_parse_boot_argn("lapisear_gain", &ear_gain_fixed, sizeof(ear_gain_fixed));
	(void)PE_parse_boot_argn("lapisbuzz_test", &buzz_test, sizeof(buzz_test));
	(void)PE_parse_boot_argn("lapissph_rate", &sph_rate_fixed, sizeof(sph_rate_fixed));
	{
		/* k294: lapisdata=0: no data bearer at all (no MIPC data calls, no DPMAIF): calls as in k253-k267 */
		int data = 1;

		(void)PE_parse_boot_argn("lapisdata", &data, sizeof(data));
		if (!data) {
			data_off = 1;
			data_q = DATA_STEPS;
			printf("LAPIS DATA: lapisdata=0: no data bearer this run (calls only)\n");
		}
	}
	if (kernel_thread_start(modem_state_thread, enabled == 45 ? (void *)45 : enabled == 44 ? (void *)44 : enabled == 43 ? (void *)43 : enabled == 42 ? (void *)42 : enabled == 41 ? (void *)41 : enabled == 40 ? (void *)40 : enabled == 39 ? (void *)39 : enabled == 38 ? (void *)38 : enabled == 37 ? (void *)37 : enabled == 36 ? (void *)36 : enabled == 35 ? (void *)35 : enabled == 34 ? (void *)34 : enabled == 33 ? (void *)33 : enabled == 32 ? (void *)32 : enabled == 31 ? (void *)31 : enabled == 30 ? (void *)30 : enabled == 29 ? (void *)29 : enabled == 28 ? (void *)28 : enabled == 27 ? (void *)27 : enabled == 26 ? (void *)26 : enabled == 25 ? (void *)25 : enabled == 24 ? (void *)24 : enabled == 23 ? (void *)23 : enabled == 22 ? (void *)22 : enabled == 21 ? (void *)21 : enabled == 20 ? (void *)20 : enabled == 19 ? (void *)19 : enabled == 18 ? (void *)18 : enabled == 17 ? (void *)17 : enabled == 16 ? (void *)16 : enabled == 15 ? (void *)15 : enabled == 14 ? (void *)14 : enabled == 13 ? (void *)13 : enabled == 12 ? (void *)12 : enabled == 11 ? (void *)11 : enabled == 10 ? (void *)10 : enabled == 9 ? (void *)9 : enabled == 8 ? (void *)8 : enabled == 7 ? (void *)7 : enabled == 6 ? (void *)6 : enabled == 5 ? (void *)5 : enabled == 4 ? (void *)4 : enabled == 3 ? (void *)3 : enabled == 2 ? (void *)1 : NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
		printf(enabled == 45 ? "LAPIS HS: at 20 s: k378: k375 + the internet PDN brought back when the modem drops it (+EIF ifdown)\n" : enabled == 44 ? "LAPIS HS: at 20 s: k272: data brought up with MIPC (DATA_SET_DATA_ALLOW, DATA_ACT_CALL) as Android does\n" : enabled == 43 ? "LAPIS HS: at 20 s: k253's normal calls plus dialing from the Phone app (hw.cell)\n" : enabled == 42 ? "LAPIS HS: at 20 s: k252's call audio in normal calls (no time limit, radio stays on)\n" : enabled == 41 ? "LAPIS HS: at 20 s: k251 with PCM_0 as clock master (Android's call), two mic channels\n" : enabled == 40 ? "LAPIS HS: at 20 s: k250 with a 34 s call in four mic phases\n" : enabled == 39 ? "LAPIS HS: at 20 s: k249 with mic channel 1 to both modem channels\n" : enabled == 38 ? "LAPIS HS: at 20 s: k248 plus the call audio path (AFE routes, speakers + mic)\n" : enabled == 37 ? "LAPIS HS: at 20 s: k247 with the speech channel sequence from 0\n" : enabled == 36 ? "LAPIS HS: at 20 s: k246 plus the read-only DPMAIF clock probe\n" : enabled == 35 ? "LAPIS HS: at 20 s: k245 plus data-bearer queries (CGDCONT?, CGACT?, CGPADDR, CGCONTRDP)\n" : enabled == 34 ? "LAPIS HS: at 20 s: k244 plus SPH_ON after the answer and SPH_OFF before hanging up\n" : enabled == 33 ? "LAPIS HS: at 20 s: k243 with the incoming call found by AT+CLCC each second\n" : enabled == 32 ? "LAPIS HS: at 20 s: k242, radio on 40-172 s, an incoming call answered then hung up\n" : enabled == 31 ? "LAPIS HS: at 20 s: k241, then the radio on from 40 s to 112 s (registration status)\n" : enabled == 30 ? "LAPIS HS: at 20 s: k240 with 512 RAM overlays\n" : enabled == 29 ? "LAPIS HS: at 20 s: k239, then AT+EFUN=0 and SIM queries\n" : enabled == 28 ? "LAPIS HS: at 20 s: k238, SIM pins read and more SIM AT queries\n" : enabled == 27 ? "LAPIS HS: at 20 s: k237 with the SIM GPIO numbers answered\n" : enabled == 26 ? "LAPIS HS: at 20 s: k236, then SIM status AT queries from 30 s\n" : enabled == 25 ? "LAPIS HS: at 20 s: k235, then read-only AT commands on ttyC0 from 30 s\n" : enabled == 24 ? "LAPIS HS: at 20 s: k234 with FS replies sent without the assert bit\n" : enabled == 23 ? "LAPIS HS: at 20 s: k233 with long FS replies split\n" : enabled == 22 ? "LAPIS HS: at 20 s: k232 with split FS requests joined\n" : enabled == 21 ? "LAPIS HS: at 20 s: k231 with CMPT_READ_EX and MOVE served\n" : enabled == 20 ? "LAPIS HS: at 20 s: k230 with FS reply op words marked 0xffff0000\n" : enabled == 19 ? "LAPIS HS: at 20 s: k229 with the modem's own log lines said\n" : enabled == 18 ? "LAPIS HS: at 20 s: k228 with the NVRAM cache memory zeroed before the start call\n" : enabled == 17 ? "LAPIS HS: at 20 s: k227 with RAM writes that grow as needed\n" : enabled == 16 ? "LAPIS HS: at 20 s: k226 with CMPT_READ/CMPT_WRITE served (writes in RAM)\n" : enabled == 15 ? "LAPIS HS: at 20 s: k225 with the modem's RESTORE requests answered (file there: 0)\n" : enabled == 14 ? "LAPIS HS: at 20 s: k224 with the modem's NVRAM files served from UFS (read only, writes in RAM)\n" : enabled == 13 ? "LAPIS HS: at 20 s: k223 with the modem's FS requests said and answered not found\n" : enabled == 12 ? "LAPIS HS: at 20 s: k222 with md1drdi read at the right UFS offset (header checked)\n" : enabled == 11 ? "LAPIS HS: at 20 s: k221 with the AMMS COPY done from md1drdi on UFS (read only)\n" : enabled == 10 ? "LAPIS HS: at 20 s: k220 with the AMMS DRDI INIT answered and COPY ranges said\n" : enabled == 9 ? "LAPIS HS: at 20 s: k219 with the band-detect GPIOs answered (190..193 = 0,0,1,0)\n" : enabled == 8 ? "LAPIS HS: at 20 s: k218, then the modem's queues read and its RPC requests answered\n" : enabled == 7 ? "LAPIS HS: at 20 s: CCIF rings formatted before the start call, then k217's handshake and reads\n" : enabled == 6 ? "LAPIS HS: at 20 s: k216's handshake, then the modem's exception record read\n" : enabled == 5 ? "LAPIS HS: at 20 s: k214's boot, then the modem's runtime-data query answered as Android does\n" : enabled == 4 ? "LAPIS CCIF: at 20 s: k214's power cycle and start call, then the AP CCIF watched (read only)\n" : enabled == 3 ? "LAPIS MODEM POWER: at 20 s: Android's power cycle, then the start call, then the status\n" : enabled == 2 ? "LAPIS MODEM BOOT: at 20 s: the start call if the modem waits (0x544300F0), then its status\n" :
		    "LAPIS MODEM STATE: will ask ATF at 20 s and 40 s (read-type questions only)\n");
	}
}

/* k285: en1 over DPMAIF */
#include "lapis_cell.c"

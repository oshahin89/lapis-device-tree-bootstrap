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
 */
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

extern vm_offset_t ml_io_map(vm_offset_t, vm_size_t);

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

static int modem_booted, modem_quick, modem_rings, modem_nvcache_clear, modem_at, modem_sim, modem_gpionum, modem_sim2, modem_efun0, modem_ovl512;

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
	if ((uint32_t)r.a1 != 0x544300f0U || (*pwr & (1u << 30)) == 0) {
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
	ccci_smc(LAPIS_MD_POWER_CONFIG, LAPIS_MD_KERNEL_BOOT_UP, &r);
	printf("LAPIS MODEM POWER: set MD boot slave: ret=%#llx boot_status_0=%#llx boot_status_1=%#llx boot_slave=%#llx\n",
	    r.a0, r.a1, r.a2, r.a3);
	for (int t = 0; t <= (modem_quick ? 10 : 600); t++) {
		ccci_smc(LAPIS_MD_POWER_CONFIG, LAPIS_MD_BOOT_STATUS, &r);
		if ((uint32_t)r.a1 == 0x544300f1U) {
			modem_booted = 1;
		}
		if (r.a0 != last.a0 || r.a1 != last.a1 || r.a2 != last.a2 || t == (modem_quick ? 10 : 600)) {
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

static void
dump_exception_area(const char *when)
{
	volatile uint8_t *ex = (volatile uint8_t *)ml_io_map(0x8c010000, 0x10000);
	char run[97];
	int n = 0, shown = 0;

	printf("LAPIS EXREC: exception area 0x8c010000 %s\n", when);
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
				if (digits >= 10) {
					for (int m = k - 9; m <= k; m++) {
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
static uint16_t rpc_seq;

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


/* k236: the AT port's text, line by line, long digit runs masked */
static void
say_at_text(const uint8_t *t, uint32_t n)
{
	char line[160];
	uint32_t k = 0, digits = 0;

	for (uint32_t i = 0; i <= n; i++) {
		uint8_t c = i < n ? t[i] : '\n';

		if (c == '\r' || c == '\n' || k >= sizeof(line) - 2) {
			if (k > 0) {
				line[k] = 0;
				printf("LAPIS AT <: %s\n", line);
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
	static uint16_t at_seq;
	uint32_t len = (uint32_t)strlen(cmd);

	pkt[0] = 0;
	pkt[1] = 16 + len;
	pkt[2] = 12u | ((uint32_t)(at_seq++ & 0x7fff) << 16) | (1u << 31);
	pkt[3] = 0;
	memcpy(&pkt[4], cmd, len);
	printf("LAPIS AT >: %.*s -> %s\n", (int)(len - 1), cmd, ring_put(5, pkt, 16 + len) == 0 ? "sent" : "NOT sent");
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

			printf("LAPIS RX: q%d %d bytes: data %08x %08x ch %u seq %u reserved %#x\n", q, n, msg[0], msg[1], ch,
			    (msg[2] >> 16) & 0x7fff, msg[3]);
			if (ch == 32 && n >= 24) {
				serve_rpc(msg, n);
			} else if (ch == 10 && modem_at && n > 16) {
				say_at_text((const uint8_t *)&msg[4], (uint32_t)n - 16);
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
static void
modem_boot_and_answer(void)
{
	volatile uint32_t *ccif, *sram, *rt;
	uint32_t rch = 0, busy, start, last_r, last_b = ~0u, last_s = ~0u;
	clock_sec_t sec;
	clock_usec_t usec;
	uint64_t cnt;
	int t, dumps = 0, exrec_at = -1;

	modem_power_cycle_and_boot_quick();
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
	last_r = ~0u;
	if (modem_serve) {
		rings = (volatile uint32_t *)ml_io_map(0x8c043000, 0xb5000);
	}
	for (t = 0; t <= 6000; t++) {
		rch = ccif[4]; busy = ccif[1]; start = ccif[2];
		if (modem_serve && (rch & 0x7fff)) {
			serve_queues(ccif, rch);
			rch = ccif[4];
		}
		if (rch != last_r || busy != last_b || start != last_s) {
			printf("LAPIS HS: +%d0 ms: RCHNUM %#x BUSY %#x START %#x\n", t, rch, busy, start);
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

			if (modem_efun0) {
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
	if (kernel_thread_start(modem_state_thread, enabled == 30 ? (void *)30 : enabled == 29 ? (void *)29 : enabled == 28 ? (void *)28 : enabled == 27 ? (void *)27 : enabled == 26 ? (void *)26 : enabled == 25 ? (void *)25 : enabled == 24 ? (void *)24 : enabled == 23 ? (void *)23 : enabled == 22 ? (void *)22 : enabled == 21 ? (void *)21 : enabled == 20 ? (void *)20 : enabled == 19 ? (void *)19 : enabled == 18 ? (void *)18 : enabled == 17 ? (void *)17 : enabled == 16 ? (void *)16 : enabled == 15 ? (void *)15 : enabled == 14 ? (void *)14 : enabled == 13 ? (void *)13 : enabled == 12 ? (void *)12 : enabled == 11 ? (void *)11 : enabled == 10 ? (void *)10 : enabled == 9 ? (void *)9 : enabled == 8 ? (void *)8 : enabled == 7 ? (void *)7 : enabled == 6 ? (void *)6 : enabled == 5 ? (void *)5 : enabled == 4 ? (void *)4 : enabled == 3 ? (void *)3 : enabled == 2 ? (void *)1 : NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
		printf(enabled == 30 ? "LAPIS HS: at 20 s: k240 with 512 RAM overlays\n" : enabled == 29 ? "LAPIS HS: at 20 s: k239, then AT+EFUN=0 and SIM queries\n" : enabled == 28 ? "LAPIS HS: at 20 s: k238, SIM pins read and more SIM AT queries\n" : enabled == 27 ? "LAPIS HS: at 20 s: k237 with the SIM GPIO numbers answered\n" : enabled == 26 ? "LAPIS HS: at 20 s: k236, then SIM status AT queries from 30 s\n" : enabled == 25 ? "LAPIS HS: at 20 s: k235, then read-only AT commands on ttyC0 from 30 s\n" : enabled == 24 ? "LAPIS HS: at 20 s: k234 with FS replies sent without the assert bit\n" : enabled == 23 ? "LAPIS HS: at 20 s: k233 with long FS replies split\n" : enabled == 22 ? "LAPIS HS: at 20 s: k232 with split FS requests joined\n" : enabled == 21 ? "LAPIS HS: at 20 s: k231 with CMPT_READ_EX and MOVE served\n" : enabled == 20 ? "LAPIS HS: at 20 s: k230 with FS reply op words marked 0xffff0000\n" : enabled == 19 ? "LAPIS HS: at 20 s: k229 with the modem's own log lines said\n" : enabled == 18 ? "LAPIS HS: at 20 s: k228 with the NVRAM cache memory zeroed before the start call\n" : enabled == 17 ? "LAPIS HS: at 20 s: k227 with RAM writes that grow as needed\n" : enabled == 16 ? "LAPIS HS: at 20 s: k226 with CMPT_READ/CMPT_WRITE served (writes in RAM)\n" : enabled == 15 ? "LAPIS HS: at 20 s: k225 with the modem's RESTORE requests answered (file there: 0)\n" : enabled == 14 ? "LAPIS HS: at 20 s: k224 with the modem's NVRAM files served from UFS (read only, writes in RAM)\n" : enabled == 13 ? "LAPIS HS: at 20 s: k223 with the modem's FS requests said and answered not found\n" : enabled == 12 ? "LAPIS HS: at 20 s: k222 with md1drdi read at the right UFS offset (header checked)\n" : enabled == 11 ? "LAPIS HS: at 20 s: k221 with the AMMS COPY done from md1drdi on UFS (read only)\n" : enabled == 10 ? "LAPIS HS: at 20 s: k220 with the AMMS DRDI INIT answered and COPY ranges said\n" : enabled == 9 ? "LAPIS HS: at 20 s: k219 with the band-detect GPIOs answered (190..193 = 0,0,1,0)\n" : enabled == 8 ? "LAPIS HS: at 20 s: k218, then the modem's queues read and its RPC requests answered\n" : enabled == 7 ? "LAPIS HS: at 20 s: CCIF rings formatted before the start call, then k217's handshake and reads\n" : enabled == 6 ? "LAPIS HS: at 20 s: k216's handshake, then the modem's exception record read\n" : enabled == 5 ? "LAPIS HS: at 20 s: k214's boot, then the modem's runtime-data query answered as Android does\n" : enabled == 4 ? "LAPIS CCIF: at 20 s: k214's power cycle and start call, then the AP CCIF watched (read only)\n" : enabled == 3 ? "LAPIS MODEM POWER: at 20 s: Android's power cycle, then the start call, then the status\n" : enabled == 2 ? "LAPIS MODEM BOOT: at 20 s: the start call if the modem waits (0x544300F0), then its status\n" :
		    "LAPIS MODEM STATE: will ask ATF at 20 s and 40 s (read-type questions only)\n");
	}
}

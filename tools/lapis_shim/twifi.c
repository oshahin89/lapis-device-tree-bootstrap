/*
 * Read CONNSYS state at the LK handoff and optionally test WFSYS power.
 * Bases: /consys@18000000 in the Lapis runtime FDT. Offsets and fields:
 * MediaTek connv2 mt6878_pos_gen.c and mt6878_consys_reg_offset.h.
 */
#include <stdint.h>
#include "console.h"
#if defined(LAPIS_WIFI_SCAN_FW_LOG_STARTUP_BYTES_PROBE) || defined(LAPIS_WIFI_AFTER_SCAN_RESET_PROBE)
#include "pstore.h"
#endif
#ifdef LAPIS_WIFI_SCAN_FW_LOG_STARTUP_BYTES_PROBE
#if !defined(LAPIS_WIFI_SCAN_FW_LOG_LIFECYCLE_PROBE) || !defined(LAPIS_DUAL_PROBE)
#error "Startup-log byte capture requires the dual lifecycle probe"
#endif
#endif
#if defined(LAPIS_WIFI_DMA_PROBE) && !defined(LAPIS_QEMU)
#include "twifi_dma_fdt.h"
#endif
#if defined(LAPIS_WIFI_POWER_PROBE) && !defined(LAPIS_QEMU)
#include "dual.h"
#endif

#if (defined(LAPIS_WIFI_BEFORE_SCAN_RESET_PROBE) || defined(LAPIS_WIFI_AFTER_SCAN_RESET_PROBE)) && \
    ((!defined(LAPIS_WIFI_USB_ENTRY_GATE) && !defined(LAPIS_WIFI_SCAN_DISPATCH_WM_WORD_PROBE)) || \
    !defined(LAPIS_DUAL_PROBE) || \
    !defined(LAPIS_WIFI_WM_LIVENESS_PROBE) || !defined(LAPIS_WIFI_SCAN_POLL_RESET_PROBE) || \
    !defined(LAPIS_WIFI_SCAN_PROBE) || !defined(LAPIS_WIFI_POWER_PROBE) || \
    defined(LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL))
#error "The scan reset checkpoint requires the dual WM scan baseline and a diagnostic entry path"
#endif
#if defined(LAPIS_WIFI_BEFORE_SCAN_RESET_PROBE) && defined(LAPIS_WIFI_AFTER_SCAN_RESET_PROBE)
#error "Choose one scan reset checkpoint"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_TX_PROBE) && !defined(LAPIS_WIFI_AFTER_SCAN_RESET_PROBE)
#error "The TX completion checkpoint requires the dispatch reset probe"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_RX_PROBE) && !defined(LAPIS_WIFI_SCAN_DISPATCH_TX_PROBE)
#error "The RX checkpoint requires the TX completion checkpoint"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_RESUME_PROBE) && \
    (!defined(LAPIS_WIFI_SCAN_DISPATCH_RX_PROBE) || !defined(LAPIS_WIFI_STOCK_BSS0_NOTIFY_PROBE))
#error "The resume checkpoint requires RX sampling and the stock BSS 0 notification"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_PC_PROBE) && !defined(LAPIS_WIFI_SCAN_DISPATCH_RESUME_PROBE)
#error "The WM PC checkpoint requires the BSS resume comparison"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_PC_IDLE_PROBE) && !defined(LAPIS_WIFI_SCAN_DISPATCH_PC_PROBE)
#error "The idle comparison requires the WM PC checkpoint"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_PC_SAMPLES_PROBE) && !defined(LAPIS_WIFI_SCAN_DISPATCH_PC_PROBE)
#error "The WM PC samples require the WM PC checkpoint"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_WM_WORD_PROBE) && \
    (!defined(LAPIS_WIFI_SCAN_DISPATCH_PC_SAMPLES_PROBE) || !defined(LAPIS_WIFI_DMA_PROBE))
#error "The WM entry word requires PC sampling and the CONNSYS EMI reservation check"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_WM_CALLER_PROBE) && !defined(LAPIS_WIFI_SCAN_DISPATCH_WM_WORD_PROBE)
#error "The WM caller capture requires the WM entry-word checkpoint"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_WM_EXCEPTION_PROBE) && !defined(LAPIS_WIFI_SCAN_DISPATCH_WM_WORD_PROBE)
#error "The WM exception capture requires the entry-word checkpoint"
#endif
#if defined(LAPIS_WIFI_MT6631_SPI_PROFILE_PROBE) && !defined(LAPIS_WIFI_RF_CLOCK_PROBE)
#error "The MT6631 SPI profile requires the WLAN clock setup"
#endif
#if defined(LAPIS_WIFI_MT6631_ID_PROBE) && !defined(LAPIS_WIFI_MT6631_SPI_PROFILE_PROBE)
#error "The MT6631 ID comparison requires the tested MT6631 SPI profile"
#endif
#if defined(LAPIS_WIFI_MT6631_TOP_CLOCK_PROBE) && !defined(LAPIS_WIFI_MT6631_ID_PROBE)
#error "The MT6631 top-clock comparison requires the tested MT6631 identity"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_WM_SRAM_PROBE) && \
    (!defined(LAPIS_WIFI_SCAN_DISPATCH_WM_EXCEPTION_PROBE) || !defined(LAPIS_WIFI_SCAN_CCIF_LOG_DIAG))
#error "The WM SRAM capture requires the exception screen and a validated WLAN aperture"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_WM_SCRATCH_PROBE) && !defined(LAPIS_WIFI_SCAN_DISPATCH_WM_EXCEPTION_PROBE)
#error "The WM scratch capture requires the exception screen"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_WM_BUS_PROBE) && \
    (!defined(LAPIS_WIFI_SCAN_DISPATCH_WM_EXCEPTION_PROBE) || !defined(LAPIS_WIFI_VENDOR_STARTUP_PROBE))
#error "The WM bus comparison requires the exception screen and vendor timeout setup"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_NO_RESUME_PROBE) && \
    (!defined(LAPIS_WIFI_SCAN_DISPATCH_WM_EXCEPTION_PROBE) || defined(LAPIS_WIFI_SCAN_DISPATCH_PC_IDLE_PROBE))
#error "The no-resume comparison requires a scan and the exception screen"
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_WM_LR_PROBE) && !defined(LAPIS_WIFI_SCAN_DISPATCH_NO_RESUME_PROBE)
#error "The WM link history requires the no-resume scan baseline"
#endif

#ifndef LAPIS_QEMU
#define SPM_CONN_PWR_CON		0x1c001e04UL
#define INFRA_PROTECT_READY_0	0x10001c4cUL
#define INFRA_PROTECT_READY_1	0x10001c5cUL
#define MCU_PROTECT_READY	0x10001c9cUL
#define WFSYS_TOP_POWER		0x18000010UL
#define WFSYS_CPU_RESET		0x18000120UL
#define WFSYS_SLEEP_STATUS	0x18001444UL
#define CONNSYS_POWER_STATES	0x18060a10UL
#define CONNSYS_RGU_ON_DBG	0x18060a08UL
#define CONNSYS_CLKGEN_ON_DBG	0x18060a0cUL
#define WFSYS_TOP_REQUEST	(1u << 7)
#define WFSYS_POWER_ACK_MASK	(1u << 6)
#define WFSYS_BUS_RESET_N	(1u << 30)
#define WFSYS_SLEEP_PROTECT	((1u << 31) | (1u << 29))

static uint32_t read_status(uintptr_t address)
{
	return *(volatile const uint32_t *)address;
}

#ifdef LAPIS_WIFI_PMIC_READ
/*
 * The PMIC registers that follow Wi-Fi on stock Android (captures/lapis_wifi_android_pmic_toggle_2026-12-06.txt,
 * debugfs regmap dumps with Wi-Fi on, off, on): the rails consys uses (mt6363_vcn13, mt6363_vrfio18, mt6369_vcn33_1)
 * and the MT6685 clock buffer. Read only, through PMIF SWINF channel 2 as tpmic.c does, at the LK handoff, to see
 * which of them the shim starts without. A register that does not answer reads 0xfff.
 */
#define PMIF_BASE	0x1cc04000UL
#define PMIF_CH		2u
#define PMIF_SW		(PMIF_BASE + 0x800u + 0x40u * PMIF_CH)
#define PMIF_FSM(sta)	(((sta) >> 1) & 7u)

static int pmif_wait(uint32_t want)
{
	for (int i = 0; i < 200000; i++) {
		if (PMIF_FSM(read_status(PMIF_SW + 0x28)) == want)
			return 1;
	}
	return 0;
}

static uint32_t pmic_rd(uint32_t sid, uint32_t addr)
{
	if (!pmif_wait(0))
		return 0xfffu;
	*(volatile uint32_t *)(PMIF_SW + 0x00) = (3u << 30) | (sid << 24) | (addr & 0xffffu);
	__asm__ volatile("dsb sy" ::: "memory");
	if (!pmif_wait(6))
		return 0xfffu;
	uint32_t v = read_status(PMIF_SW + 0x14) & 0xffu;
	*(volatile uint32_t *)(PMIF_SW + 0x24) = 1;
	__asm__ volatile("dsb sy" ::: "memory");
	return v;
}

#if defined(LAPIS_WIFI_PMIC_ENABLE) || defined(LAPIS_WIFI_RAIL_ENABLE)
/* one PMIC byte written through the same channel (SWINF WDATA_31_0 at +0x04, as Linux spmi-mtk-pmif's
 * PMIF_SWINF_0_WDATA_31_0 = ACC + 4 -- the first build used +0x10 and no write landed -- then the extended-long
 * write command) */
static int pmic_wr(uint32_t sid, uint32_t addr, uint32_t value)
{
	if (!pmif_wait(0))
		return 0;
	*(volatile uint32_t *)(PMIF_SW + 0x04) = value & 0xffu;
	__asm__ volatile("dsb sy" ::: "memory");
	*(volatile uint32_t *)(PMIF_SW + 0x00) = (3u << 30) | (1u << 29) | (sid << 24) | (addr & 0xffffu);
	__asm__ volatile("dsb sy" ::: "memory");
	return pmif_wait(0);
}
#endif

#ifdef LAPIS_WIFI_PMIC_ENABLE
/*
 * The consys supplies and clock buffer as stock Android has them with Wi-Fi on: in each register only the bits that
 * differ between Android's Wi-Fi on and off (mask = on ^ off) are set to Android's on value, the rest left as LK left
 * them; registers that looked like counters or status (0x0191, 0x8191, 0x9dbb) are not written. The handoff capture
 * (captures/lapis_wifi_pmic_handoff_2026-12-06.txt) had MT6369 0xa414 and MT6319 0x141c at Android's off values, MT6363's
 * rail words at values of LK's own and the MT6685 clock buffer partly on.
 */
static void enable_consys_pmic(void)
{
	static const struct { uint32_t sid, addr, on, off; } regs[] = {
		{ 6, 0x141c, 0x01, 0x00 },                              /* MT6319 */
		{ 5, 0xa414, 0x92, 0x00 },                              /* MT6369 */
		{ 4, 0x1b44, 0x46, 0x45 }, { 4, 0x1e10, 0x46, 0x45 },  /* MT6363 */
		{ 4, 0x1e0e, 0x65, 0x67 }, { 4, 0x1e0f, 0x65, 0x67 },
		{ 9, 0x0f9d, 0x01, 0x02 }, { 9, 0x0fa3, 0x00, 0x01 }, { 9, 0x118c, 0x01, 0x09 }, /* MT6685 clock buffer */
		{ 9, 0x1b9a, 0x03, 0x00 }, { 9, 0x1baa, 0x00, 0x03 },
	};
	for (unsigned i = 0; i < sizeof(regs) / sizeof(regs[0]); i++) {
		uint32_t mask = regs[i].on ^ regs[i].off, before = pmic_rd(regs[i].sid, regs[i].addr);
		if (before > 0xffu)
			continue;
		uint32_t want = (before & ~mask) | (regs[i].on & mask);
		int ok = want == before || pmic_wr(regs[i].sid, regs[i].addr, want);
		for (volatile int d = 0; d < 200000; d++)
			;
		con_hex2("LAPIS WIFI PMIC SET", "sid_reg=", (regs[i].sid << 16) | regs[i].addr, ok ? " before_after=" : " WRITE_FAILED=",
		    (before << 8) | pmic_rd(regs[i].sid, regs[i].addr));
	}
}
#endif

/*
 * The consys rails' own controls, from the stock mt6363-regulator.ko / mt6369-regulator.ko tables (vendor_boot):
 * VCN13 enable 0x1d07 bit 0 (MT6363), VRFIO18 enable 0x1bcd bit 0 (MT6363), VCN33_1 enable 0x1c3f bit 0 (MT6369), each
 * with the seven bytes after it, beside Android's values (the same with Wi-Fi on or off: Android keeps them on).
 */
static void log_consys_rails(void)
{
	static const struct { uint32_t sid, addr, android; } regs[] = {
		{ 4, 0x1d07, 0x01 },
		{ 4, 0x1d08, 0x11 },
		{ 4, 0x1d09, 0x00 },
		{ 4, 0x1d0a, 0x03 },
		{ 4, 0x1d0b, 0x03 },
		{ 4, 0x1d0c, 0x00 },
		{ 4, 0x1d0d, 0x00 },
		{ 4, 0x1d0e, 0x06 },
		{ 4, 0x1bcd, 0x03 },
		{ 4, 0x1bce, 0x11 },
		{ 4, 0x1bcf, 0x00 },
		{ 4, 0x1bd0, 0x30 },
		{ 4, 0x1bd1, 0x03 },
		{ 4, 0x1bd2, 0xc0 },
		{ 4, 0x1bd3, 0x03 },
		{ 4, 0x1bd4, 0x80 },
		{ 5, 0x1c3f, 0x03 },
		{ 5, 0x1c40, 0x01 },
		{ 5, 0x1c41, 0x00 },
		{ 5, 0x1c42, 0x30 },
		{ 5, 0x1c43, 0x03 },
		{ 5, 0x1c44, 0x80 },
		{ 5, 0x1c45, 0x01 },
		{ 5, 0x1c46, 0x80 }
	};
	for (unsigned i = 0; i < sizeof(regs) / sizeof(regs[0]); i++) {
		uint32_t v = pmic_rd(regs[i].sid, regs[i].addr);
		con_hex2("LAPIS WIFI RAIL", "sid_reg=", (regs[i].sid << 16) | regs[i].addr, v == regs[i].android ? " ANDROID=" : " DIFFERS(lk<<8|android)=",
		    v == regs[i].android ? v : (v << 8) | regs[i].android);
	}
}

#ifdef LAPIS_WIFI_RAIL_ENABLE
/*
 * The two consys rails LK leaves off (captures/lapis_wifi_rail_handoff_2026-12-06.txt: MT6363 VRFIO18 0x1bcd and
 * MT6369 VCN33_1 0x1c3f read 0, their following control bytes 0 too, where Android has them on), set as Android has
 * them: the voltage first (VRFIO18 vsel 0x1f2c low nibble 0xc, VCN33_1 vsel 0x1db1 low nibble 0xd -- mask 0xf in the
 * stock regulator tables), then the control bytes after the enable, then the enable (0x03), then 2 ms, then all read
 * back. VCN13 (0x1d07) is already on at the handoff (it feeds the panel too) and is left alone.
 */
static void enable_consys_rails(void)
{
	static const struct { uint32_t sid, addr, value, mask; } steps[] = {
		{ 4, 0x1f2c, 0x0c, 0x0f }, { 5, 0x1db1, 0x0d, 0x0f },                  /* voltages first */
		{ 4, 0x1bd1, 0x03, 0xff }, { 4, 0x1bd2, 0xc0, 0xff }, { 4, 0x1bd3, 0x03, 0xff },  /* VRFIO18 controls */
		{ 5, 0x1c43, 0x03, 0xff }, { 5, 0x1c44, 0x80, 0xff }, { 5, 0x1c45, 0x01, 0xff },  /* VCN33_1 controls */
		{ 4, 0x1bcd, 0x03, 0xff }, { 5, 0x1c3f, 0x03, 0xff },                  /* the enables */
	};
	uint32_t before[sizeof(steps) / sizeof(steps[0])];
	for (unsigned i = 0; i < sizeof(steps) / sizeof(steps[0]); i++) {
		before[i] = pmic_rd(steps[i].sid, steps[i].addr);
		if (before[i] > 0xffu)
			continue;
		uint32_t want = (before[i] & ~steps[i].mask) | (steps[i].value & steps[i].mask);
		if (want != before[i])
			(void)pmic_wr(steps[i].sid, steps[i].addr, want);
	}
	uint64_t t0, t, f;
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
	__asm__ volatile("mrs %0, cntvct_el0" : "=r"(t0));
	do
		__asm__ volatile("mrs %0, cntvct_el0" : "=r"(t));
	while (t - t0 < f / 500);
	for (unsigned i = 0; i < sizeof(steps) / sizeof(steps[0]); i++)
		con_hex2("LAPIS WIFI RAIL SET", "sid_reg=", (steps[i].sid << 16) | steps[i].addr, " before_after=",
		    (before[i] << 8) | pmic_rd(steps[i].sid, steps[i].addr));
}
#endif

#ifdef LAPIS_WIFI_ADIE_ID_READ
/*
 * The A-die's own chip ID over the top SPI, as the stock conninfra.ko's connsys_a_die_cfg_mt6878 does for MT6631
 * (no GPIO-mode switch: that is MT6637's): top clock 0x18003120 bit 0 (on at the handoff), the A-die reset released
 * (conn_reg[4] = 0x18001000 + 0x10, bit 0: connsys_a_die_cfg_deassert_adie_reset), then consys_spi_read(SYS_SPI_TOP,
 * 0x24): the SPI master at 0x18042000 (conn_reg[14]), table entry 5 -- status +0x00 busy bit 5, address +0x50 with the
 * read flag 0xb000, write data +0x54 (0), read data +0x58. MT6631 answers 0x6631xxxx (Android: 0x66318b01).
 */
#define ADIE_RSTB_REG	0x18001010UL
#define RF_SPI_BASE	0x18042000UL

static int adie_spi_idle(void)
{
	for (int i = 0; i < 100000; i++)
		if (!(read_status(RF_SPI_BASE) & (1u << 5)))
			return 1;
	return 0;
}

#ifdef LAPIS_WIFI_RC_PROBE
/*
 * The A-die's 26 MHz clock: on this board Wi-Fi/BT/GPS/MCU (SRCLKEN RC subsystems 6..9) take XO-BBCK2/RFCK1A of the
 * MT6685, which the SRCLKEN RC (0x1c00d000) turns on when a subsystem asks. Per subsystem n: cfg +0x20+4n, status
 * +0x114+4n; from the stock clkbuf.ko rc_cfg: bit 3 sw_srclken_rc_en (software owns the request), bits 5:4 sw_rc_req
 * (bit 4 = sw_fpm_en, full-power mode). Android (Wi-Fi on): wf m08 cfg 0x1c029c82, mcu m09 0x1c029c82, bt m07
 * 0x1c029c92, gps m06 0x1c029c82; central rc_cfg 0x110, cfg1 0x104014e5, cfg2 0x1010, cfg3 0x400f, cfg4 0x02020800,
 * pmrc_en 0x190, subsys_inf 0x04003bff.
 */
#define SRCLKEN_RC_BASE	0x1c00d000UL

static void wait_ms(unsigned ms)
{
	uint64_t t0, t, f;
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
	__asm__ volatile("mrs %0, cntvct_el0" : "=r"(t0));
	do
		__asm__ volatile("mrs %0, cntvct_el0" : "=r"(t));
	while (t - t0 < f / 1000 * ms);
}

static void log_srclken_rc(const char *when)
{
	static const struct { uint32_t off, android; } regs[] = {
		{ 0x00, 0x110 }, { 0x04, 0x104014e5 }, { 0x08, 0x1010 }, { 0x1c, 0x400f }, { 0x5c, 0x02020800 },
		{ 0x10, 0x190 }, { 0xbc, 0x04003bff }, { 0x20, 0x1c029c92 }, { 0x38, 0x1c029c82 }, { 0x3c, 0x1c029c92 },
		{ 0x40, 0x1c029c82 }, { 0x44, 0x1c029c82 }, { 0x100, 0 }, { 0x104, 0 }, { 0x10c, 0 }, { 0x114, 0 },
		{ 0x12c, 0 }, { 0x130, 0 }, { 0x134, 0 }, { 0x138, 0 },
	};
	con_str("LAPIS WIFI RC", when);
	for (unsigned i = 0; i < sizeof(regs) / sizeof(regs[0]); i++) {
		uint32_t v = read_status(SRCLKEN_RC_BASE + regs[i].off);
		con_hex2("LAPIS WIFI RC", "off=", regs[i].off,
		    regs[i].off >= 0x100 ? " sta=" : v == regs[i].android ? " ANDROID=" : " DIFFERS=", v);
	}
}
#endif

static uint32_t read_adie_id(void)
{
	uint32_t rst = read_status(ADIE_RSTB_REG), ck = read_status(0x18003120UL);
	con_hex2("LAPIS WIFI ADIE", "rstb_reg=", rst, " top_ck=", ck);
	if (!(rst & 1u)) {
		*(volatile uint32_t *)ADIE_RSTB_REG = rst | 1u;
		__asm__ volatile("dsb sy" ::: "memory");
		for (volatile int d = 0; d < 200000; d++)
			;
	}
	uint32_t id = 0xdeadbeefu;
	int idle0 = adie_spi_idle();
	if (idle0) {
		*(volatile uint32_t *)(RF_SPI_BASE + 0x50) = 0xb000u | 0x24u;
		__asm__ volatile("dsb sy" ::: "memory");
		*(volatile uint32_t *)(RF_SPI_BASE + 0x54) = 0;
		__asm__ volatile("dsb sy" ::: "memory");
		for (volatile int d = 0; d < 20000; d++)
			;
		if (adie_spi_idle())
			id = read_status(RF_SPI_BASE + 0x58);
	}
	con_hex2("LAPIS WIFI ADIE", "rstb_after=", read_status(ADIE_RSTB_REG), " spi_sta=", read_status(RF_SPI_BASE));
	con_hex2("LAPIS WIFI ADIE", "chip_id(top spi 0x24)=", id, (id >> 16) == 0x6631u ? " MT6631_OK=" : " NOT_6631=", idle0);
	return id;
}

#ifdef LAPIS_WIFI_RC_PROBE
static void adie_clock_probe(void)
{
	log_srclken_rc("SRCLKEN RC before the A-die read");
	/* conninfra's a_die_cfg first writes the co-clock type: 26M co-clock -> 1 at conn_reg[19] (0x18053800) + 0x3c */
	con_hex2("LAPIS WIFI ADIE", "coclock_3c_before=", read_status(0x1805383cUL), " android=", 1);
	*(volatile uint32_t *)0x1805383cUL = 1;
	__asm__ volatile("dsb sy" ::: "memory");
	if ((read_adie_id() >> 16) == 0x6631u)
		return;
	/* ask the RC for the clock ourselves: Wi-Fi (8) and MCU (9) in software mode, full power */
	for (unsigned n = 8; n <= 9; n++) {
		uintptr_t cfg = SRCLKEN_RC_BASE + 0x20 + 4 * n;
		*(volatile uint32_t *)cfg = read_status(cfg) | (1u << 3) | (1u << 4);
	}
	__asm__ volatile("dsb sy" ::: "memory");
	wait_ms(5);
	log_srclken_rc("SRCLKEN RC after the software FPM request (wf, mcu)");
	con_hex2("LAPIS WIFI PMIC", "mt6685_1b9a=", pmic_rd(9, 0x1b9a), " 118c=", pmic_rd(9, 0x118c));
	(void)read_adie_id();
}
#endif
#endif

static void log_consys_pmic(const char *when)
{
	static const struct { uint32_t sid, addr, on, off; } regs[] = {
		{ 4, 0x0008, 0x40, 0x40 }, { 5, 0x0008, 0x21, 0x21 }, { 6, 0x0008, 0x11, 0x11 }, { 9, 0x0008, 0x30, 0x30 },
		{ 4, 0x1b44, 0x46, 0x45 }, { 4, 0x1e10, 0x46, 0x45 }, { 4, 0x1e0e, 0x65, 0x67 }, { 4, 0x1e0f, 0x65, 0x67 },
		{ 4, 0x0191, 0x63, 0x60 }, { 4, 0x9dbb, 0x38, 0x40 },
		{ 5, 0xa414, 0x92, 0x00 }, { 5, 0x0191, 0x63, 0x62 },
		{ 6, 0x141c, 0x01, 0x00 },
		{ 9, 0x0f9d, 0x01, 0x02 }, { 9, 0x0fa3, 0x00, 0x01 }, { 9, 0x118c, 0x01, 0x09 }, { 9, 0x1b9a, 0x03, 0x00 },
		{ 9, 0x1baa, 0x00, 0x03 },
	};
	con_str("LAPIS WIFI PMIC", when);
	for (unsigned i = 0; i < sizeof(regs) / sizeof(regs[0]); i++) {
		uint32_t v = pmic_rd(regs[i].sid, regs[i].addr);
		con_hex2("LAPIS WIFI PMIC", "sid_reg=", (regs[i].sid << 16) | regs[i].addr,
		    v == regs[i].on ? " ANDROID_ON=" : v == regs[i].off ? " ANDROID_OFF=" : " OTHER=", v);
	}
}
#endif

#ifdef LAPIS_WIFI_POWER_PROBE
#define WFSYS_SLEEP_CONTROL	0x18001440UL
#define WFSYS_POWER_KEY		0x57460000u
#define WFSYS_DMA_PROTECT	(1u << 25)
#define WFSYS_DMA_STATUS	0x184c300cUL
#define WFSYS_IP_VERSION	0x184b0010UL

static void write_control(uintptr_t address, uint32_t value)
{
	*(volatile uint32_t *)address = value;
	__asm__ volatile("dsb sy" ::: "memory");
}

static uint64_t ticks(void)
{
	uint64_t now;
	__asm__ volatile("mrs %0, cntvct_el0" : "=r"(now));
	return now;
}

static int wait_status_ms(uintptr_t address, uint32_t mask, uint32_t expected,
    uint32_t milliseconds)
{
	uint64_t freq;
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(freq));
	uint64_t start = ticks();
	do {
		if ((read_status(address) & mask) == expected)
			return 1;
	} while (ticks() - start < freq * milliseconds / 1000);
	return 0;
}

static int wait_status(uintptr_t address, uint32_t mask, uint32_t expected)
{
	return wait_status_ms(address, mask, expected, 100);
}

#ifdef LAPIS_WIFI_ROM_CRC
/* Active LK puts WLAN after the BT and GNSS images in the CONNSYS EMI
 * reservation: 0x85e00000 + 0x2e0000 + 0x0a0000. */
#define WFSYS_ROM_EMI		0x86180000UL
#define WFSYS_FORCE_WAKE	0x180601a4UL
#define CONNSYS_RESTORE_STATUS	0x18001210UL
#define WFSYS_MON_ENABLE	0x18060b00UL
#define WFSYS_MON_SELECT	0x18060b04UL
#define WFSYS_MON_OUTPUT	0x18060b10UL
#define WFSYS_ROM_IDLE		0x1d1eu
#define WFSYS_ROM_INDEX		0x184c1604UL
#define WFSYS_PC_LOG		0x18023610UL
#define WFSYS_EMI_REMAP		0x18060354UL
#define WFSYS_EMI_LOCK		0x18060364UL
#define WFSYS_EMI_MODE		0x18060368UL
#define WFSYS_PERI_REMAP	0x1804b364UL
#define WFSYS_REMAP_MASK	0x000fffffu
#define WFSYS_PERI_LK		0x1100u
#define WFSYS_PERI_ANDROID	0x1000u
#define WFSYS_DEBUG_REMAP	0x18400120UL
#define WFSYS_DEBUG_CONTROL	0x18500000UL
#define WFSYS_COEX0		0x18012060UL
#define WFSYS_COEX1		0x18012070UL
#define WFSYS_COEX0_MASK	0x01010101u
#define WFSYS_COEX1_MASK	0x00000101u
#define COEX_SET_OFFSET		4u
#define COEX_CLEAR_OFFSET	8u
#define CONNSYS_SYSRAM_PDN	0x18000050UL
#define CONNSYS_SYSRAM_SLP	0x18000054UL
#define CONNSYS_EXT_MEM_PDN	0x18000070UL
#define CONNSYS_EXT_MEM_SLP	0x18000074UL
#define CONNSYS_WB_WF_CK	0x18003070UL
#define CONNSYS_WB_WF_WAKE	0x18003074UL
#define CONNSYS_ADIE_TOP_CLK	0x18003120UL
#define CONNSYS_ADIE_TOP_CLK_EN	(1u << 0)
#define CONNSYS_ADIE_TOP_CLK_BUSY	(1u << 1)
#define CONNSYS_AFE_EN_03	0x18041008UL
#define CONNSYS_AFE_EN_04	0x1804115cUL
#define CONNSYS_AFE_TOP_01	0x1804100cUL
#define CONNSYS_HOST_CLK_CTL	0x1800e120UL
#define CONNSYS_EMI_PATH_START	0x1804b070UL
#define CONNSYS_EMI_PATH_END	0x1804b074UL
#define CONNSYS_EMI_CTL_0	0x18011100UL
#define CONNSYS_EMI_SLPPROT_DDR	(1u << 18)
#if defined(LAPIS_WIFI_DDR_TIMEOUT_PROBE) || defined(LAPIS_WIFI_ATF_REMAP_PROBE)
static int wm_rom_result;

static const char *wm_rom_summary(void)
{
	if (wm_rom_result > 0)
		return "WM ROM reached idle";
	if (wm_rom_result < 0)
		return "WM ROM idle timed out";
	return "WM test skipped";
}
#endif

#ifdef LAPIS_WIFI_ATF_REMAP_PROBE
/* The installed MT6878 driver uses this firmware interface for EMI setup. */
static uint32_t request_atf_emi_remap(void)
{
	register uint64_t x0 __asm__("x0") = 0xc2000534ULL;
	register uint64_t x1 __asm__("x1") = 70;
	register uint64_t x2 __asm__("x2") = 0;
	register uint64_t x3 __asm__("x3") = 0;
	register uint64_t x4 __asm__("x4") = 0;
	register uint64_t x5 __asm__("x5") = 0;
	register uint64_t x6 __asm__("x6") = 0;
	register uint64_t x7 __asm__("x7") = 0;
	__asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3),
	    "+r"(x4), "+r"(x5), "+r"(x6), "+r"(x7) : :
	    "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
	return (uint32_t)x0;
}
#endif

#ifdef LAPIS_WIFI_DDR_TIMEOUT_PROBE
#define CONNSYS_EMI_DDR_LIMIT_MASK	0x00007ff0u
#define CONNSYS_EMI_DDR_LIMIT_VENDOR	0x00003ff0u
#define CONNSYS_EMI_DDR_UPDATE		(1u << 15)
#define CONNSYS_EMI_DDR_TIMER_FIELDS	(CONNSYS_EMI_DDR_LIMIT_MASK | CONNSYS_EMI_DDR_UPDATE)

static uint32_t ddr_timer_limit, ddr_timer_active, ddr_first_addr, ddr_final_pc;

static int start_ddr_timeout_probe(void)
{
	uint32_t before = read_status(CONNSYS_EMI_CTL_0);
	con_hex2("LAPIS WIFI DDR timeout", "before=", before, 0, 0);
	if (before == 0xdeadfeedu || before == UINT32_MAX ||
	    !(before & CONNSYS_EMI_SLPPROT_DDR) || (before & CONNSYS_EMI_DDR_TIMER_FIELDS)) {
		con_str("LAPIS WIFI", "DDR timeout test skipped: unexpected initial control");
		return 0;
	}

	/* Same load sequence as MT6878 first-power-on, with the update bit
	 * initially low. Do not infer the hidden counter from its readback. */
	write_control(CONNSYS_EMI_CTL_0, before | CONNSYS_EMI_DDR_LIMIT_VENDOR);
	ddr_timer_limit = read_status(CONNSYS_EMI_CTL_0);
	if ((ddr_timer_limit & CONNSYS_EMI_DDR_TIMER_FIELDS) == CONNSYS_EMI_DDR_LIMIT_VENDOR)
		write_control(CONNSYS_EMI_CTL_0, ddr_timer_limit | CONNSYS_EMI_DDR_UPDATE);
	ddr_timer_active = read_status(CONNSYS_EMI_CTL_0);
	con_hex2("LAPIS WIFI DDR timeout", "limit step=", ddr_timer_limit,
	    " active=", ddr_timer_active);
	return 1;
}

static void finish_ddr_timeout_probe(void)
{
	uint32_t current = read_status(CONNSYS_EMI_CTL_0);
	if (current != 0xdeadfeedu && current != UINT32_MAX)
		write_control(CONNSYS_EMI_CTL_0, current & ~CONNSYS_EMI_DDR_TIMER_FIELDS);
	uint32_t restored = read_status(CONNSYS_EMI_CTL_0);
	con_hex2("LAPIS WIFI DDR timeout", "register after clear=", restored, 0, 0);
}
#endif
#define CONNSYS_DDIE_EFUSE	0x18011020UL
#define CONNSYS_SYSRAM_ADIE	0x18053800UL
#define CONNSYS_SYSRAM_DDIE	0x18053820UL
#define CONNSYS_SYSRAM_RADIO	0x18053834UL
#define CONNSYS_SYSRAM_BUILD	0x18053838UL
#define CONNSYS_SYSRAM_CLOCK	0x1805383cUL

struct wfsys_clocks {
	uint32_t wake, added0, added1;
};

#ifdef LAPIS_WIFI_CONNINFRA_ACK_PROBE
#define CONNINFRA_OFF_POWER_CTL	0x18000000UL
#define CONNINFRA_OFF_POWER_ACK	0x18000418UL
#define CONNINFRA_OFF_POWER_KEY	0x494e0000u
#define CONNINFRA_OFF_ACK_MASK	(1u << 6)
#define CONNINFRA_OFF_ACKS	((1u << 25) | (1u << 24))

/* Named status registers from the MT6878 CONN_RGU_ON register layout. */
static void log_conninfra_rgu(const char *label)
{
	con_hex2(label, "INFRA_OFF_CTL=", read_status(CONNINFRA_OFF_POWER_CTL),
	    " INFRA_OFF_ACK=", read_status(CONNINFRA_OFF_POWER_ACK));
	con_hex2(label, "INFRA_OFF_ST=", read_status(0x18000408UL),
	    " WFSYS_ST=", read_status(0x18000400UL));
	con_hex2(label, "WFSYS_ACK=", read_status(0x18000410UL),
	    " SYSRAM_PDN_ST=", read_status(0x18000440UL));
	con_hex2(label, "SYSRAM_ISO_ST=", read_status(0x1800044cUL),
	    " EXT_MEM_PDN_ST=", read_status(0x18000450UL));
	con_hex2(label, "EXT_MEM_ISO_ST=", read_status(0x1800045cUL), 0, 0);
}

static int set_conninfra_ack_mask(uint32_t mask_bit)
{
	uint32_t current = read_status(CONNINFRA_OFF_POWER_CTL);
	uint32_t desired = (current & 0xffffu & ~CONNINFRA_OFF_ACK_MASK) | mask_bit;
	if ((current & CONNINFRA_OFF_ACK_MASK) != mask_bit)
		write_control(CONNINFRA_OFF_POWER_CTL, CONNINFRA_OFF_POWER_KEY | desired);
	uint32_t actual = read_status(CONNINFRA_OFF_POWER_CTL);
	con_hex2("LAPIS WIFI", "INFRA_OFF_CTL expected=", desired, " actual=", actual);
	return (actual & CONNINFRA_OFF_ACK_MASK) == mask_bit;
}
#endif

/* Read back the platform fields configured by mt6878_pos_gen.c while
 * CONNSYS is awake. Sample settings only, with no RF calibration access. */
static void log_conninfra_platform(void)
{
	con_hex2("LAPIS WIFI", "SYSRAM_HW_PDN=", read_status(CONNSYS_SYSRAM_PDN),
	    " SYSRAM_HW_SLP=", read_status(CONNSYS_SYSRAM_SLP));
	con_hex2("LAPIS WIFI", "EXT_MEM_HW_PDN=", read_status(CONNSYS_EXT_MEM_PDN),
	    " EXT_MEM_HW_SLP=", read_status(CONNSYS_EXT_MEM_SLP));
	con_hex2("LAPIS WIFI", "WB_WF_CK=", read_status(CONNSYS_WB_WF_CK),
	    " WB_WF_WAKE=", read_status(CONNSYS_WB_WF_WAKE));
	con_hex2("LAPIS WIFI", "AFE_DIG_EN_02=", read_status(0x18041004UL),
	    " AFE_DIG_EN_03=", read_status(CONNSYS_AFE_EN_03));
	con_hex2("LAPIS WIFI", "AFE_DIG_TOP_01=", read_status(CONNSYS_AFE_TOP_01),
	    " AFE_PLL_STB_TIME=", read_status(0x180410f4UL));
	con_hex2("LAPIS WIFI", "AFE_DIG_EN_04=", read_status(CONNSYS_AFE_EN_04),
	    " RF_SPI_STATE=", read_status(0x18042000UL));
	con_hex2("LAPIS WIFI", "ADIE_CHIP_ID=", read_status(CONNSYS_SYSRAM_ADIE),
	    " RADIO_STATUS=", read_status(CONNSYS_SYSRAM_RADIO));
	con_hex("LAPIS WIFI SYSRAM_CLOCK_TYPE", read_status(CONNSYS_SYSRAM_CLOCK));
	con_hex("LAPIS WIFI CONNSYS_HOST_CLK_CTL", read_status(CONNSYS_HOST_CLK_CTL));
	con_hex2("LAPIS WIFI", "EMI_PATH_START=", read_status(CONNSYS_EMI_PATH_START),
	    " EMI_PATH_END=", read_status(CONNSYS_EMI_PATH_END));
}

/* The vendor driver forces CONNSYS awake and enables the PTA clocks
 * before requesting WFSYS power. Keep them enabled through rollback. */
static int prepare_rom_clocks(struct wfsys_clocks *saved)
{
	saved->wake = read_status(WFSYS_FORCE_WAKE);
	saved->added0 = 0;
	saved->added1 = 0;
	write_control(WFSYS_FORCE_WAKE, saved->wake | 1u);
	if (!wait_status(CONNSYS_RESTORE_STATUS, 1u << 16, 1u << 16)) {
		con_str("LAPIS WIFI", "ROM test skipped: CONNSYS restore acknowledgement timed out");
		return 0;
	}

	uint32_t coex0 = read_status(WFSYS_COEX0);
	uint32_t coex1 = read_status(WFSYS_COEX1);
	saved->added0 = WFSYS_COEX0_MASK & ~coex0;
	saved->added1 = WFSYS_COEX1_MASK & ~coex1;
	write_control(WFSYS_COEX0 + COEX_SET_OFFSET, saved->added0);
	write_control(WFSYS_COEX1 + COEX_SET_OFFSET, saved->added1);
	uint32_t enabled0 = read_status(WFSYS_COEX0);
	uint32_t enabled1 = read_status(WFSYS_COEX1);
	con_hex2("LAPIS WIFI", "COEX0 baseline=", coex0, " COEX1 baseline=", coex1);
	con_hex2("LAPIS WIFI", "COEX0 enabled=", enabled0, " COEX1 enabled=", enabled1);
	if ((enabled0 & WFSYS_COEX0_MASK) != WFSYS_COEX0_MASK ||
	    (enabled1 & WFSYS_COEX1_MASK) != WFSYS_COEX1_MASK)
		return 0;

	con_str("LAPIS WIFI", "reading platform state before WFSYS power");
	log_conninfra_platform();
#ifdef LAPIS_WIFI_CONNINFRA_ACK_PROBE
	log_conninfra_rgu("LAPIS WIFI RGU baseline");
#endif
	return 1;
}

static void restore_rom_clocks(const struct wfsys_clocks *saved)
{
	if (saved->added0)
		write_control(WFSYS_COEX0 + COEX_CLEAR_OFFSET, saved->added0);
	if (saved->added1)
		write_control(WFSYS_COEX1 + COEX_CLEAR_OFFSET, saved->added1);
	int clocks_restored = (!saved->added0 || !(read_status(WFSYS_COEX0) & saved->added0)) &&
	    (!saved->added1 || !(read_status(WFSYS_COEX1) & saved->added1));
	write_control(WFSYS_FORCE_WAKE, saved->wake);
	if (!clocks_restored || read_status(WFSYS_FORCE_WAKE) != saved->wake) {
		con_str("LAPIS WIFI", "CONNSYS clock restore could not be verified");
		dual_power_reboot();
	}
	con_str("LAPIS WIFI", "original CONNSYS clock state verified");
}

#if defined(LAPIS_WIFI_MEMORY_PROBE) || defined(LAPIS_WIFI_RF_CLOCK_PROBE) || \
    defined(LAPIS_WIFI_EMI_PATH_PROBE) || defined(LAPIS_WIFI_SYSRAM_PROBE) || \
    defined(LAPIS_WIFI_DDR_SLEEP_PROBE)
#define LAPIS_WIFI_PLATFORM_CONTROLS
/* Fields that the MT6878 vendor driver programs before WFSYS power-on. */
static const struct {
	uintptr_t address;
	uint32_t mask, setting;
} platform_controls[] = {
#ifdef LAPIS_WIFI_DDR_SLEEP_PROBE
	/* MT6878 low-power initialization selects the DDR ACK behavior on
	 * sleep transitions. The independent timeout counter is edge-loaded. */
	{ CONNSYS_EMI_CTL_0, CONNSYS_EMI_SLPPROT_DDR, CONNSYS_EMI_SLPPROT_DDR },
#endif
#ifdef LAPIS_WIFI_EMI_PATH_PROBE
	/* From consys_init_conninfra_sysram_mt6878_gen(); addresses are
	 * the CONNSYS bus window, not AP physical addresses. */
	{ CONNSYS_HOST_CLK_CTL, 3u, 3u },
	{ CONNSYS_EMI_PATH_START, UINT32_MAX, 0x04000000u },
	{ CONNSYS_EMI_PATH_END, UINT32_MAX, 0x43ffffffu },
#endif
#ifdef LAPIS_WIFI_MEMORY_PROBE
	{ CONNSYS_SYSRAM_PDN, 3u, 0u },
	{ CONNSYS_SYSRAM_SLP, 3u, 3u },
	{ CONNSYS_EXT_MEM_PDN, 1u, 0u },
	{ CONNSYS_EXT_MEM_SLP, 1u, 1u },
#endif
#ifdef LAPIS_WIFI_RF_CLOCK_PROBE
	{ CONNSYS_WB_WF_CK, 0x0fff0fffu, 0x0fff0a04u },
	{ CONNSYS_WB_WF_WAKE, 0x0fff0fffu, 0x0fff0080u },
#ifdef LAPIS_WIFI_MT6631_SPI_PROFILE_PROBE
	/* Remaining fields in the MT6631 sleep-top setup in stock conninfra. */
	{ 0x18003078UL, 0x0fff0fffu, 0x0fff0fffu },
	{ 0x1800307cUL, 0x00000fffu, 0x00000a08u },
	{ 0x18003080UL, 0x00000fffu, 0x00000084u },
	{ 0x18003084UL, 0x00000fffu, 0x00000a10u },
	{ 0x18003088UL, 0x0fff0fffu, 0x0fff0a0cu },
	{ 0x1800308cUL, 0x00000fffu, 0x00000fffu },
	{ 0x18003090UL, 0x00000fffu, 0x00000fffu },
#endif
	{ CONNSYS_AFE_EN_04, 1u << 31, 0u },
	{ CONNSYS_AFE_EN_03, 0x7700u, 0x4400u },
	{ CONNSYS_AFE_TOP_01, 0x78000u, 0x68000u },
#endif
#ifdef LAPIS_WIFI_SYSRAM_PROBE
	/* Values for this MT6631 Lapis with a 26 MHz co-clock. The D-die
	 * value comes from the read-only hardware register at runtime. */
	{ CONNSYS_SYSRAM_DDIE, UINT32_MAX, 0u },
	{ CONNSYS_SYSRAM_ADIE, UINT32_MAX, 0x66318b01u },
	{ CONNSYS_SYSRAM_BUILD, UINT32_MAX, 0u },
	{ CONNSYS_SYSRAM_CLOCK, UINT32_MAX, 1u },
	{ CONNSYS_SYSRAM_RADIO, UINT32_MAX, 1u << 3 },
#elif defined(LAPIS_WIFI_MT6631_ID_PROBE)
	/* Stock Lapis writes this ID to shared SYSRAM. WM caches it during boot. */
	{ CONNSYS_SYSRAM_ADIE, UINT32_MAX, 0x66318b01u },
#endif
#ifdef LAPIS_WIFI_MT6631_TOP_CLOCK_PROBE
	{ CONNSYS_ADIE_TOP_CLK, CONNSYS_ADIE_TOP_CLK_EN, CONNSYS_ADIE_TOP_CLK_EN },
#endif
};

#define PLATFORM_CONTROL_COUNT (sizeof(platform_controls) / sizeof(platform_controls[0]))

static int set_platform_controls(const uint32_t saved[PLATFORM_CONTROL_COUNT], int restore)
{
	int verified = 1;
	for (unsigned i = 0; i < PLATFORM_CONTROL_COUNT; i++) {
		uintptr_t address = platform_controls[i].address;
		uint32_t mask = platform_controls[i].mask;
		uint32_t field = restore ? saved[i] & mask : platform_controls[i].setting;
#ifdef LAPIS_WIFI_SYSRAM_PROBE
		if (!restore && address == CONNSYS_SYSRAM_DDIE)
			field = read_status(CONNSYS_DDIE_EFUSE);
#endif
		uint32_t current = read_status(address);
#ifdef LAPIS_WIFI_MT6631_SPI_PROFILE_PROBE
		if (!restore && address >= CONNSYS_WB_WF_CK && address <= 0x18003090UL)
			con_hex2("LAPIS WIFI RF-SPI baseline", "reg=", (uint32_t)address, " value=", current);
#endif
#ifdef LAPIS_WIFI_DDR_SLEEP_PROBE
		if (address == CONNSYS_EMI_CTL_0 &&
		    (current == 0xdeadfeedu || current == UINT32_MAX ||
		    saved[i] == 0xdeadfeedu || saved[i] == UINT32_MAX)) {
			con_str("LAPIS WIFI", "DDR sleep configuration unreadable");
			verified = 0;
			continue;
		}
#endif
		if ((current & mask) != field)
			write_control(address, (current & ~mask) | field);
#ifdef LAPIS_WIFI_MT6631_TOP_CLOCK_PROBE
		if (address == CONNSYS_ADIE_TOP_CLK) {
			int ready = wait_status(address, CONNSYS_ADIE_TOP_CLK_BUSY, 0);
			uint32_t raw = read_status(address);
			con_hex2("LAPIS WIFI A-die top clock", "initial=", current, " result=", raw);
			if (!ready || raw == UINT32_MAX || raw == 0xdeadfeedu)
				verified = 0;
		}
#endif
		uint32_t actual = read_status(address) & mask;
		const char *label = restore ? "LAPIS WIFI platform restored" : "LAPIS WIFI platform active";
		if (address == CONNSYS_SYSRAM_DDIE)
			con_hex2(label, "reg=", (uint32_t)address, " verified=", actual == field);
		else
			con_hex2(label, "reg=", (uint32_t)address, " value=", actual);
		if (actual != field)
			verified = 0;
	}
	return verified;
}

static void restore_platform_controls(const uint32_t saved[PLATFORM_CONTROL_COUNT])
{
	if (!set_platform_controls(saved, 1)) {
		con_str("LAPIS WIFI", "CONNSYS platform restore could not be verified");
		dual_power_reboot();
	}
	con_str("LAPIS WIFI", "original CONNSYS platform controls verified");
}
#endif

_Static_assert(LAPIS_WIFI_ROM_SIZE > 0 && LAPIS_WIFI_ROM_SIZE <= 0x300000 &&
    !(LAPIS_WIFI_ROM_SIZE & 3u), "invalid WLAN firmware size");

static uint32_t firmware_crc(void)
{
	uint32_t crc = UINT32_MAX;
	for (uint32_t off = 0; off < LAPIS_WIFI_ROM_SIZE; off += 4) {
		crc ^= read_status(WFSYS_ROM_EMI + off);
		for (unsigned bit = 0; bit < 32; bit++)
			crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
	}
	return ~crc;
}

static void log_rom_state(const char *label)
{
	uint32_t reset = read_status(WFSYS_CPU_RESET);
	uint32_t monitor = read_status(WFSYS_MON_OUTPUT);
	uint32_t index = read_status(WFSYS_ROM_INDEX);
	uint32_t pc = read_status(WFSYS_PC_LOG);
	uint32_t infra = read_status(INFRA_PROTECT_READY_0);
	uint32_t mcu = read_status(MCU_PROTECT_READY);
	con_hex2(label, "WM_RST=", reset, " MON=", monitor);
	con_hex2(label, "ROM_INDEX=", index, " WM_PC=", pc);
	con_hex2(label, "CONN2AP_rx_prot=", (infra >> 8) & 1u, " tx_prot=", (mcu >> 1) & 1u);
	con_hex2(label, "PWR_STATES=", read_status(CONNSYS_POWER_STATES),
	    " RGU_ON_DBG=", read_status(CONNSYS_RGU_ON_DBG));
	con_hex2(label, "CLKGEN_ON_DBG=", read_status(CONNSYS_CLKGEN_ON_DBG), 0, 0);
#ifdef LAPIS_WIFI_CONNINFRA_ACK_PROBE
	log_conninfra_rgu(label);
#endif
}

#ifdef LAPIS_WIFI_VENDOR_STARTUP_PROBE
/* Read-only fields used by soc7_0_DumpAhbApbTimeout(). */
static void log_wfsys_bus_status(const char *label)
{
	con_hex2(label, "AHB_APB_ADDR=", read_status(0x184f0444UL),
	    " AHB_APB_CMD=", read_status(0x184f0430UL));
	con_hex2(label, "AHB_APB_ID=", read_status(0x184f044cUL),
	    " AHB_APB_NODE=", read_status(0x184f0450UL));
	con_hex2(label, "CONN2AP_INFO0=", read_status(0x1804b040UL),
	    " CONN2AP_INFO1=", read_status(0x1804b044UL));
	con_hex2(label, "CONN2AP_WDATA=", read_status(0x1804b048UL), 0, 0);
}

/* MediaTek's soc7_0_DumpConnDbgCtrl() selector values for the WM bus
 * debug view. Use the saved mux settings again before resetting WM. */
static void log_wfsys_core_debug(void)
{
	const uintptr_t mode_reg = 0x18023604UL;
	const uintptr_t select_reg = 0x18023628UL;
	const uintptr_t data_reg = 0x18023608UL;
	uint32_t mode = read_status(mode_reg);
	uint32_t select = read_status(select_reg);
	write_control(mode_reg, (mode & ~7u) | 4u);
	if ((read_status(mode_reg) & 7u) == 4u) {
		for (uint32_t index = 1; index <= 15; index++) {
			uint32_t selector = (index << 16) | 1u;
			write_control(select_reg, selector);
			con_hex2("LAPIS WIFI WM core", "sel=", selector, " value=", read_status(data_reg));
		}
		for (uint32_t selector = 0x10002; selector <= 0x10003; selector++) {
			write_control(select_reg, selector);
			con_hex2("LAPIS WIFI WM core", "sel=", selector, " value=", read_status(data_reg));
		}
	} else {
		con_str("LAPIS WIFI", "WM core debug selector unavailable");
	}
	write_control(select_reg, select);
	write_control(mode_reg, mode);
	if (read_status(select_reg) != select || (read_status(mode_reg) & 7u) != (mode & 7u)) {
		con_str("LAPIS WIFI", "WM core debug selector restore could not be verified");
		dual_power_reboot();
	}
}

static void log_wfsys_stall(void)
{
	log_wfsys_bus_status("LAPIS WIFI stalled");
	con_hex("LAPIS WIFI stalled WM_LP", read_status(0x18023608UL));
	/* The established 0x810f0000 remap exposes DEBUG_CTRL_RESULT_2..18. */
	for (uint32_t index = 2; index <= 18; index++) {
		uintptr_t addr = 0x18500400UL + 4u * index;
		con_hex2("LAPIS WIFI WM debug", "index=", index, " value=", read_status(addr));
	}
	log_wfsys_core_debug();
}
#endif

#ifdef LAPIS_WIFI_WM_TIMELINE_PROBE
#ifdef LAPIS_WIFI_EMI_ACK_PROBE
/* Off-domain MT6878 CONN_CFG, sampled only with the fabric awake. */
struct emi_ack_sample {
	uint32_t control, ack, wlan_request, probe, probe1;
};

static struct emi_ack_sample sample_emi_ack(void)
{
	struct emi_ack_sample sample;
	sample.control = read_status(CONNSYS_EMI_CTL_0);
	sample.ack = read_status(0x18011104UL);
	sample.wlan_request = read_status(0x18011114UL);
	sample.probe = read_status(0x18011130UL);
	sample.probe1 = read_status(0x18011134UL);
	return sample;
}

static void print_emi_ack(const char *label, const struct emi_ack_sample *sample)
{
	con_hex2(label, "OFF_EMI_CTL_0=", sample->control, " OFF_EMI_CTL_1=", sample->ack);
	con_hex2(label, "EMI_CTL_WF=", sample->wlan_request, " EMI_PROBE=", sample->probe);
	con_hex2(label, "EMI_PROBE_1=", sample->probe1, 0, 0);
}
#endif

#ifdef LAPIS_WIFI_EMI_ROUTE_PROBE
/* MT6878 CONN_CFG_ON and CONN_BUS_CR. These snapshots do not write
 * any route, sleep-protection or timeout controls. */
struct emi_route_sample {
	uint32_t emi_ctl, conn2ap_sleep, emi_sleep, gals_debug;
	uint32_t axi_ar, axi_r, axi_busy;
};

static struct emi_route_sample sample_emi_route(void)
{
	struct emi_route_sample sample;
	sample.emi_ctl = read_status(0x180013a0UL);
	sample.conn2ap_sleep = read_status(0x18001404UL);
	sample.emi_sleep = read_status(0x18001408UL);
	sample.gals_debug = read_status(0x1804b320UL);
	sample.axi_ar = read_status(0x1804b050UL);
	sample.axi_r = read_status(0x1804b05cUL);
	sample.axi_busy = read_status(0x1804b064UL);
	return sample;
}

static void print_emi_route(const char *label, const struct emi_route_sample *sample)
{
	con_hex2(label, "EMI_CTL_0=", sample->emi_ctl, " CONN2AP_SLP=", sample->conn2ap_sleep);
	con_hex2(label, "EMI_SLP=", sample->emi_sleep, " GALS_DBG=", sample->gals_debug);
	con_hex2(label, "AXI_S1_AR=", sample->axi_ar, " AXI_S1_R=", sample->axi_r);
	con_hex2(label, "AXI_S1_BUSY=", sample->axi_busy, 0, 0);
}
#endif

struct wm_sample {
	uint64_t ticks;
	uint32_t pc, monitor, index, bus_info, bus_address;
#ifdef LAPIS_WIFI_EMI_ACK_PROBE
	struct emi_ack_sample emi;
#endif
};

static struct wm_sample sample_wm(uint64_t now, uint32_t bus_info)
{
	struct wm_sample sample;
	sample.ticks = now;
	sample.bus_info = bus_info;
	sample.bus_address = read_status(0x1804b044UL);
	sample.pc = read_status(WFSYS_PC_LOG);
	sample.monitor = read_status(WFSYS_MON_OUTPUT);
	sample.index = read_status(WFSYS_ROM_INDEX);
#ifdef LAPIS_WIFI_EMI_ACK_PROBE
	sample.emi = sample_emi_ack();
#endif
	return sample;
}

static void print_wm_sample(const char *label, const struct wm_sample *sample,
    uint64_t start, uint64_t frequency)
{
	uint32_t elapsed = (uint32_t)((sample->ticks - start) * 1000000 / frequency);
	con_hex2(label, "elapsed_us(hex)=", elapsed, " PC=", sample->pc);
	con_hex2(label, "BUS_INFO=", sample->bus_info, " BUS_ADDR=", sample->bus_address);
	con_hex2(label, "MON=", sample->monitor, " ROM=", sample->index);
#ifdef LAPIS_WIFI_EMI_ACK_PROBE
	print_emi_ack(label, &sample->emi);
#endif
}

/* Record the early PC and bus latch before drawing any console lines.
 * Keep the first observed latch change even between scheduled samples. */
static int trace_wm_startup(uint64_t start, uint32_t initial_bus)
{
	static const uint32_t offsets_us[] = {
		0, 10, 25, 50, 100, 250, 500, 1000, 2000, 5000,
		10000, 20000, 50000, 100000, 200000, 500000, 1000000,
	};
	struct wm_sample samples[sizeof(offsets_us) / sizeof(offsets_us[0])];
	struct wm_sample first_bus;
#ifdef LAPIS_WIFI_EMI_ROUTE_PROBE
	struct emi_route_sample first_route;
#endif
	unsigned count = 0;
	int saw_bus_change = 0, idle = 0;
	uint64_t frequency;
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frequency));
	while (count < sizeof(samples) / sizeof(samples[0])) {
		uint64_t now = ticks();
		int due = now - start >= frequency * offsets_us[count] / 1000000;
		if (saw_bus_change && !due)
			continue;
		uint32_t bus = read_status(0x1804b040UL);
		if (!saw_bus_change && bus != initial_bus && bus && bus != 0xdeadfeedu) {
			first_bus = sample_wm(now, bus);
#ifdef LAPIS_WIFI_EMI_ROUTE_PROBE
			first_route = sample_emi_route();
#endif
			saw_bus_change = 1;
		}
		if (!due)
			continue;
		samples[count] = sample_wm(now, bus);
		idle = samples[count].monitor == WFSYS_ROM_IDLE ||
		    samples[count].index == WFSYS_ROM_IDLE;
		count++;
		if (idle)
			break;
	}
#ifdef LAPIS_WIFI_EMI_ROUTE_PROBE
	struct emi_route_sample final_route = sample_emi_route();
#endif
	for (unsigned i = 0; i < count; i++)
		print_wm_sample("LAPIS WIFI WM timeline", &samples[i], start, frequency);
	if (saw_bus_change) {
		print_wm_sample("LAPIS WIFI WM first bus change", &first_bus, start, frequency);
#ifdef LAPIS_WIFI_DDR_TIMEOUT_PROBE
		ddr_first_addr = first_bus.bus_address;
#endif
#ifdef LAPIS_WIFI_EMI_ROUTE_PROBE
		print_emi_route("LAPIS WIFI EMI route first bus", &first_route);
#endif
	}
#ifdef LAPIS_WIFI_EMI_ROUTE_PROBE
	print_emi_route("LAPIS WIFI EMI route final", &final_route);
#endif
	return idle;
}
#endif

#ifdef LAPIS_WIFI_READY_PROBE
/* wlanCheckWifiFunc() uses chip address 0x7c0600f0 and mask 3.
 * MT6878's CONN_HOST_CSR_TOP exposes CONN_ON_MISC directly to the AP. */
#define WFSYS_READY_STATUS	0x180600f0UL
#define WFSYS_READY_MASK	3u

static uint32_t wlan_ready_before, wlan_ready_value;
static enum {
	WLAN_READY_SKIPPED,
	WLAN_READY_UNREADABLE,
	WLAN_READY_TIMED_OUT,
	WLAN_READY_ASSERTED,
} wlan_ready_result;

static const char *wlan_ready_summary(void)
{
	switch (wlan_ready_result) {
	case WLAN_READY_ASSERTED: return "Ready asserted";
	case WLAN_READY_TIMED_OUT: return "Ready timed out";
	case WLAN_READY_UNREADABLE: return "Ready register unreadable";
	default: return "Ready skipped";
	}
}

static int wlan_status_valid(uint32_t value)
{
	return value != 0xdeadfeedu && value != 0xdeaddeadu && value != UINT32_MAX;
}

static void poll_wlan_ready(void)
{
	uint64_t frequency;
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frequency));
	uint64_t start = ticks();
	wlan_ready_result = WLAN_READY_UNREADABLE;
	do {
		uint32_t sample = read_status(WFSYS_READY_STATUS);
		if (!wlan_status_valid(sample)) {
			if (wlan_ready_result == WLAN_READY_UNREADABLE)
				wlan_ready_value = sample;
			continue;
		}
		wlan_ready_value = sample;
		wlan_ready_result = WLAN_READY_TIMED_OUT;
		if ((wlan_ready_value & WFSYS_READY_MASK) == WFSYS_READY_MASK) {
			wlan_ready_result = WLAN_READY_ASSERTED;
			break;
		}
	} while (ticks() - start < frequency * 5 / 2);
	con_str("LAPIS WIFI WLAN", wlan_ready_summary());
	con_hex2("LAPIS WIFI WLAN Ready", "before=", wlan_ready_before, " last=", wlan_ready_value);
}

#ifdef LAPIS_WIFI_HOST_OWN_PROBE
/* MT6878 CONN_HOST_CSR_TOP band-0 firmware ownership handshakes. */
#define WFSYS_BAND0_LPCTL	0x18060010UL
#define WFSYS_FW_OWN_SET	(1u << 0)
#define WFSYS_FW_OWN_CLEAR	(1u << 1)
#define WFSYS_FW_OWN_STATE	(1u << 2)
#define WFSYS_HOST_WFDMA	0x18024000UL

static int wlan_owner_checked;
static uint32_t wlan_owner_before, wlan_owner_host, wlan_owner_after;

static uint32_t read_wlan_owner(uint32_t owner)
{
	uint64_t frequency;
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frequency));
	uint64_t start = ticks();
	uint32_t sample;
	do {
		sample = read_status(WFSYS_BAND0_LPCTL);
		if (wlan_status_valid(sample) && (sample & WFSYS_FW_OWN_STATE) == owner)
			break;
	} while (ticks() - start < frequency / 10);
	return sample;
}

static void log_wfdma_ring(const char *label, uintptr_t base)
{
	con_hex2(label, "base=", read_status(base), " count=", read_status(base + 4));
	con_hex2(label, "cidx=", read_status(base + 8), " didx=", read_status(base + 12));
}

#if defined(LAPIS_WIFI_RING_PROBE) || defined(LAPIS_WIFI_DMA_PROBE)
#define WFDMA_GLO_CFG	(WFSYS_HOST_WFDMA + 0x208)
#define WFDMA_TX15	(WFSYS_HOST_WFDMA + 0x3f0)
#define WFDMA_RX2	(WFSYS_HOST_WFDMA + 0x520)
#define WFDMA_ACTIVE	0x0fu  /* TX/RX enable and busy bits */

static int wfdma_ring_matches(uintptr_t ring, uint32_t base, uint32_t count, uint32_t cidx)
{
	return read_status(ring) == base && read_status(ring + 4) == count &&
	    read_status(ring + 8) == cidx && read_status(ring + 12) == 0;
}

static void set_wfdma_ring(uintptr_t ring, uint32_t base, uint32_t count, uint32_t cidx)
{
	/* Match halWpdmaInitTxRing/RxRing. DIDX belongs to the device. */
	write_control(ring, base);
	write_control(ring + 8, cidx);
	write_control(ring + 4, count);
}
#endif

#ifdef LAPIS_WIFI_RING_PROBE
#define WFDMA_RING_COUNT	64u

/* Inactive descriptor tables in shim memory. The probe never starts DMA. */
static uint32_t wfdma_tables[2][WFDMA_RING_COUNT][4] __attribute__((aligned(64)));
static enum {
	WFDMA_RINGS_SKIPPED,
	WFDMA_RINGS_MISMATCH,
	WFDMA_RINGS_RESTORE_FAILED,
	WFDMA_RINGS_VERIFIED,
} wfdma_ring_result;

static const char *wfdma_ring_summary(void)
{
	switch (wfdma_ring_result) {
	case WFDMA_RINGS_VERIFIED: return "TX15 and RX2 verified";
	case WFDMA_RINGS_MISMATCH: return "Ring readback mismatch";
	case WFDMA_RINGS_RESTORE_FAILED: return "Ring restore unverified";
	default: return "Ring check skipped";
	}
}

static void probe_wfdma_rings(void)
{
	uint32_t cfg = read_status(WFDMA_GLO_CFG);
	uint32_t tx_count = read_status(WFDMA_TX15 + 4);
	uint32_t rx_count = read_status(WFDMA_RX2 + 4);
	uintptr_t tx = (uintptr_t)wfdma_tables[0];
	uintptr_t rx = (uintptr_t)wfdma_tables[1];
	/* The measured idle rings have no prior base, high address or indices. */
	if (!wlan_status_valid(cfg) || (cfg & WFDMA_ACTIVE) || tx_count != 0x200 ||
	    rx_count != 0x200 || !wfdma_ring_matches(WFDMA_TX15, 0, tx_count, 0) ||
	    !wfdma_ring_matches(WFDMA_RX2, 0, rx_count, 0) ||
	    tx > UINT32_MAX || rx > UINT32_MAX - sizeof(wfdma_tables[1])) {
		con_str("LAPIS WIFI WFDMA", "Ring check skipped: idle baseline differs");
		return;
	}

	set_wfdma_ring(WFDMA_TX15, (uint32_t)tx, WFDMA_RING_COUNT, 0);
	set_wfdma_ring(WFDMA_RX2, (uint32_t)rx, WFDMA_RING_COUNT, WFDMA_RING_COUNT - 1);
	int programmed = wfdma_ring_matches(WFDMA_TX15, (uint32_t)tx, WFDMA_RING_COUNT, 0) &&
	    wfdma_ring_matches(WFDMA_RX2, (uint32_t)rx, WFDMA_RING_COUNT, WFDMA_RING_COUNT - 1);
	uint32_t active_cfg = read_status(WFDMA_GLO_CFG);
	log_wfdma_ring("LAPIS WIFI WFDMA staged TX15", WFDMA_TX15);
	log_wfdma_ring("LAPIS WIFI WFDMA staged RX2", WFDMA_RX2);
	con_hex2("LAPIS WIFI WFDMA", "cfg before=", cfg, " staged=", active_cfg);

	set_wfdma_ring(WFDMA_RX2, 0, rx_count, 0);
	set_wfdma_ring(WFDMA_TX15, 0, tx_count, 0);
	uint32_t restored_cfg = read_status(WFDMA_GLO_CFG);
	int restored = wfdma_ring_matches(WFDMA_TX15, 0, tx_count, 0) &&
	    wfdma_ring_matches(WFDMA_RX2, 0, rx_count, 0) && restored_cfg == cfg;
	con_hex("LAPIS WIFI WFDMA restored GLO_CFG", restored_cfg);
	if (!restored)
		wfdma_ring_result = WFDMA_RINGS_RESTORE_FAILED;
	else if (programmed && active_cfg == cfg)
		wfdma_ring_result = WFDMA_RINGS_VERIFIED;
	else
		wfdma_ring_result = WFDMA_RINGS_MISMATCH;
	con_str("LAPIS WIFI WFDMA", wfdma_ring_summary());
	con_str("LAPIS WIFI WFDMA", restored ? "Original rings verified" : "Original rings unverified");
}
#endif

#ifdef LAPIS_WIFI_DMA_PROBE
#define WFDMA_RX0	(WFSYS_HOST_WFDMA + 0x500)
#define WFDMA_TX0	(WFSYS_HOST_WFDMA + 0x300)
#define WFDMA_TX15_PREFETCH	(WFSYS_HOST_WFDMA + 0x63c)
#define WFDMA_RX0_PREFETCH	(WFSYS_HOST_WFDMA + 0x680)
#define WFDMA_RST_DTX	(WFSYS_HOST_WFDMA + 0x20c)
#define WFDMA_RST_DRX	(WFSYS_HOST_WFDMA + 0x280)
#define WFDMA_DMA_BUSY	0xau
#define WFDMA_PREFETCH_CHAIN	(1u << 15)
#define WFDMA_DESC_DONE	(1u << 31)
#define WFDMA_DESC_LAST	(1u << 30)
#define WFDMA_TEST_COUNT	8u
#define WFDMA_RX_RINGS	8u
#define WFDMA_RX_BUFFER	0x930u
#define WFDMA_RX_STRIDE	0x1000u
#define WFDMA_RX_HEADER	24u
#if defined(LAPIS_WIFI_PHY_RESTORE_PROBE) && !defined(LAPIS_WIFI_PHY_CAL_PROBE)
#error "PHY restore requires the PHY calibration probe"
#endif
#ifdef LAPIS_WIFI_PHY_CAL_PROBE
#include "wifi_phy_probe_data.h"
#define WFDMA_PHY_CAL_EMI 0xf0b701a4u
#define WFDMA_PHY_CAL_BYTES 0x2b000u
#ifdef LAPIS_WIFI_PHY_RESTORE_PROBE
#include "wifi_phy_calibration_backup.h"
#define WFDMA_PHY_CAL_OFFSET (WFDMA_PHY_CAL_EMI & 0x00ffffffu)
#define WFDMA_PHY_CAL_COMMAND 2u
_Static_assert(sizeof(wifi_phy_calibration) == WFDMA_PHY_CAL_BYTES &&
    WFDMA_PHY_CAL_OFFSET + WFDMA_PHY_CAL_BYTES <= CONNSYS_EMI_SIZE,
    "calibration backup must fit in the CONNSYS EMI reservation");
#else
#define WFDMA_PHY_CAL_COMMAND 1u
#endif
#ifdef LAPIS_WIFI_PHY_FEM_PROBE
#define WFDMA_PHY_SEQ 2u
#else
#define WFDMA_PHY_SEQ 1u
#endif
#define WFDMA_INIT_SEQ (WFDMA_PHY_SEQ + 1u)
#define WFDMA_PHY_PACKET	(64u + sizeof(wifi_phy_data))
#define WFDMA_PHY_TAIL	0x940u
_Static_assert(sizeof(wifi_phy_data) == 532u && WFDMA_PHY_TAIL >= WFDMA_RX_BUFFER &&
    WFDMA_PHY_TAIL + WFDMA_PHY_PACKET <= WFDMA_RX_STRIDE,
    "PHY command must fit outside the RX DMA buffer");
#else
#define WFDMA_INIT_SEQ	1u
#endif
#define WFDMA_INIT_PACKET	72u
#define WFDMA_INIT_EVENT_CONNAC2X	0x0007u  /* Observed on MT6878 RX2. */
#define WFDMA_INIT_EVENT_LEGACY	0xe000u
#define WFDMA_MEMORY_SIZE	((1u + WFDMA_RX_RINGS * WFDMA_TEST_COUNT) * WFDMA_RX_STRIDE)
#define WFDMA_TEST_BASE	(WLAN_DMA_POOL_BASE + WLAN_DMA_POOL_SIZE - WFDMA_MEMORY_SIZE)
#define WFDMA_TEST_TX	WFDMA_TEST_BASE
#define WFDMA_TEST_RX	(WFDMA_TEST_BASE + 0x100u)
#define WFDMA_TEST_COMMAND	(WFDMA_TEST_BASE + 0x800u)

static uintptr_t wlan_handoff_fdt;
static uint32_t wfdma_saved_memory[WFDMA_MEMORY_SIZE / 4];
static uint32_t wfdma_tx_status, wfdma_rx_status, wfdma_fw_status;
static int wfdma_setup_ok, wfdma_sent, wfdma_has_reply, wfdma_restored;

static uint32_t wfdma_rx_buffer(unsigned ring, unsigned index)
{
	return WFDMA_TEST_BASE + WFDMA_RX_STRIDE * (1 + ring * WFDMA_TEST_COUNT + index);
}

static void prepare_wfdma_memory(void)
{
	volatile uint32_t *memory = (volatile uint32_t *)(uintptr_t)WFDMA_TEST_BASE;
	for (unsigned i = 0; i < WFDMA_MEMORY_SIZE / 4; i++) {
		wfdma_saved_memory[i] = memory[i];
		memory[i] = 0;
	}
	volatile uint32_t *tx = (volatile uint32_t *)(uintptr_t)(WFDMA_TEST_TX +
	    (WFDMA_INIT_SEQ - 1) * 16);
	tx[0] = WFDMA_TEST_COMMAND;
	tx[1] = WFDMA_DESC_LAST | (WFDMA_INIT_PACKET << 16);
	for (unsigned ring = 0; ring < WFDMA_RX_RINGS; ring++) {
		for (unsigned i = 0; i < WFDMA_TEST_COUNT; i++) {
			volatile uint32_t *rx = (volatile uint32_t *)(uintptr_t)
			    (WFDMA_TEST_RX + (ring * WFDMA_TEST_COUNT + i) * 16);
			rx[0] = wfdma_rx_buffer(ring, i);
			rx[1] = WFDMA_RX_BUFFER << 16;
		}
	}
	/* MAC TXD, init HIF header, then the zeroed LK firmware-start payload. */
	volatile uint32_t *cmd = (volatile uint32_t *)(uintptr_t)WFDMA_TEST_COMMAND;
	cmd[0] = 0x01000000u | WFDMA_INIT_PACKET;
	cmd[1] = 0x00010000u;
	cmd[8] = WFDMA_INIT_PACKET - 32;
	cmd[9] = (WFDMA_INIT_SEQ << 24) | 0xa042u;
	__asm__ volatile("dsb sy" ::: "memory");
}

static int read_wfdma_reply(void)
{
	for (unsigned i = 0; i < WFDMA_TEST_COUNT; i++) {
		uintptr_t desc = WFDMA_TEST_RX + (2 * WFDMA_TEST_COUNT + i) * 16;
		uint32_t status = read_status(desc + 4);
		if (!(status & WFDMA_DESC_DONE))
			continue;
		wfdma_rx_status = status;
		uint32_t length = (status >> 16) & 0x3fff;
		if (length < WFDMA_RX_HEADER + 12 || length > WFDMA_RX_BUFFER)
			continue;
		__asm__ volatile("dsb sy" ::: "memory");
		uintptr_t event = wfdma_rx_buffer(2, i) + WFDMA_RX_HEADER;
		uint32_t header = read_status(event), id = read_status(event + 4);
		uint32_t event_length = header & 0xffffu;
		uint32_t packet_type = header >> 16;
		if ((packet_type != WFDMA_INIT_EVENT_CONNAC2X && packet_type != WFDMA_INIT_EVENT_LEGACY) ||
		    event_length < 12 ||
		    event_length > length - WFDMA_RX_HEADER ||
		    (id & 0xffffu) != ((WFDMA_INIT_SEQ << 8) | 1u))
			continue;
		wfdma_fw_status = read_status(event + 8) & 0xffu;
		return 1;
	}
	return 0;
}

#ifdef LAPIS_WIFI_PHY_CAL_PROBE
static uintptr_t read_wfdma_phy_reply(unsigned seq, unsigned *ring_out)
{
	for (unsigned ring = 0; ring < WFDMA_RX_RINGS; ring++) {
		for (unsigned i = 0; i < WFDMA_TEST_COUNT; i++) {
			uintptr_t desc = WFDMA_TEST_RX + (ring * WFDMA_TEST_COUNT + i) * 16;
			uint32_t status = read_status(desc + 4);
			unsigned received = (status >> 16) & 0x3fffu;
			if (!(status & WFDMA_DESC_DONE) ||
			    received < WFDMA_RX_HEADER + 24 || received > WFDMA_RX_BUFFER)
				continue;
			__asm__ volatile("dsb sy" ::: "memory");
			uintptr_t event = wfdma_rx_buffer(ring, i) + WFDMA_RX_HEADER;
			uint32_t header = read_status(event);
			unsigned event_length = header & 0xffffu;
			unsigned packet_type = header >> 16;
			if (event_length < 24 || event_length > received - WFDMA_RX_HEADER ||
			    (packet_type != WFDMA_INIT_EVENT_CONNAC2X && packet_type != WFDMA_INIT_EVENT_LEGACY) ||
			    (read_status(event + 4) & 0xffffu) != ((seq << 8) | 5u) ||
			    read_status(event + 8) != 0x556789aau)
				continue;
			*ring_out = ring;
			return event;
		}
	}
	return 0;
}

static int probe_wfdma_phy_action(uint64_t frequency, unsigned seq, int fem)
{
	uint32_t buffer = wfdma_rx_buffer(WFDMA_RX_RINGS - 1, WFDMA_TEST_COUNT - 2) + WFDMA_PHY_TAIL;
	volatile uint32_t *cmd = (volatile uint32_t *)(uintptr_t)buffer;
	unsigned length = WFDMA_PHY_PACKET - (fem ? 8u : 0u);
	cmd[0] = 0x01000000u | length;
	cmd[1] = 0x00010000u;
	cmd[8] = length - 32;
	cmd[9] = (seq << 24) | 0xa008u;
	volatile uint8_t *body = (volatile uint8_t *)(uintptr_t)(buffer + 64);
	for (unsigned i = 0; i < sizeof(wifi_phy_data); i++)
		body[i] = wifi_phy_data[i];
#ifdef LAPIS_WIFI_PHY_RESTORE_PROBE
	body[12] = WFDMA_PHY_CAL_COMMAND;
#endif
	if (fem) {
		/* The vendor FEM-only request omits the first, eight-byte CAL TLV. */
		for (unsigned i = 8; i < sizeof(wifi_phy_data) - 8; i++)
			body[i] = wifi_phy_data[i + 8];
		body[4] = 3;
		body[6] = (sizeof(wifi_phy_data) - 16) & 0xffu;
		body[7] = (sizeof(wifi_phy_data) - 16) >> 8;
	}

	volatile uint32_t *tx = (volatile uint32_t *)(uintptr_t)(WFDMA_TEST_TX + (seq - 1) * 16);
	tx[0] = buffer;
	tx[1] = WFDMA_DESC_LAST | (length << 16);
	con_str("LAPIS WIFI PHY", fem ? "Submitting FEM configuration CID 0x08" :
#ifdef LAPIS_WIFI_PHY_RESTORE_PROBE
	    "Submitting calibration restore CID 0x08");
#else
	    "Submitting force calibration CID 0x08");
#endif
	__asm__ volatile("dsb sy" ::: "memory");
	write_control(WFDMA_TX15 + 8, seq);
	uint64_t start = ticks();
	uintptr_t event;
	unsigned ring;
	do {
		event = read_wfdma_phy_reply(seq, &ring);
	} while (!event && ticks() - start < frequency * 5);
	if (!event) {
		con_hex2("LAPIS WIFI PHY", "reply timed out TX=", tx[1], " DIDX=", read_status(WFDMA_TX15 + 12));
		for (ring = 0; ring < WFDMA_RX_RINGS; ring++)
			con_hex2("LAPIS WIFI PHY RX", "ring=", ring,
			    " DIDX=", read_status(WFDMA_RX0 + ring * 16 + 12));
		return 0;
	}

	uint32_t tag = read_status(event + 16);
	uint32_t result = read_status(event + 20) & 0xffffu;
	con_hex2("LAPIS WIFI PHY", "result=", result, " ring=", ring);
	con_hex("LAPIS WIFI PHY response TLV", tag);
	int done = wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 100) &&
	    wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, seq, 100);
	if (fem)
		return done && !(result & 0xff00u) &&
		    ((tag & 0xffffu) == 0 || (tag & 0xffffu) == 2);
	if ((read_status(event) & 0xffffu) < 36 || tag != 0x00100001u)
		return 0;
	uint32_t emi = read_status(event + 24), size = read_status(event + 28);
	con_hex2("LAPIS WIFI PHY", "EMI=", emi, " bytes=", size);
	return done && result == (0x80u | WFDMA_PHY_CAL_COMMAND) &&
	    emi == WFDMA_PHY_CAL_EMI && size == WFDMA_PHY_CAL_BYTES;
}

#ifdef LAPIS_WIFI_PHY_RESTORE_PROBE
static int restore_wfdma_phy_calibration(void)
{
	volatile uint32_t *emi = (volatile uint32_t *)(uintptr_t)(CONNSYS_EMI_BASE + WFDMA_PHY_CAL_OFFSET);
	for (unsigned i = 0; i < WFDMA_PHY_CAL_BYTES / sizeof(*emi); i++)
		emi[i] = wifi_phy_calibration[i];
	__asm__ volatile("dsb sy" ::: "memory");
	for (unsigned i = 0; i < WFDMA_PHY_CAL_BYTES / sizeof(*emi); i++) {
		if (emi[i] != wifi_phy_calibration[i]) {
			con_hex("LAPIS WIFI PHY calibration EMI readback failed at byte", i * sizeof(*emi));
			return 0;
		}
	}
	con_hex("LAPIS WIFI PHY calibration EMI verified bytes", WFDMA_PHY_CAL_BYTES);
	return 1;
}
#endif

static int probe_wfdma_phy_cal(uint64_t frequency)
{
#ifdef LAPIS_WIFI_PHY_FEM_PROBE
	if (!probe_wfdma_phy_action(frequency, 1, 1))
		return 0;
#endif
#ifdef LAPIS_WIFI_PHY_RESTORE_PROBE
	if (!restore_wfdma_phy_calibration())
		return 0;
#endif
	return probe_wfdma_phy_action(frequency, WFDMA_PHY_SEQ, 0);
}
#endif

#ifdef LAPIS_WIFI_CAPABILITY_PROBE
#ifdef LAPIS_WIFI_SCAN_FW_LOG_EARLY_PROBE
#if !defined(LAPIS_WIFI_SCAN_FW_LOG_ENABLE_PROBE)
#error "Early firmware log probe requires the EnableDbgLog probe"
#endif
#define WFDMA_CAP_TX (WFDMA_INIT_SEQ + 1u)
#else
#define WFDMA_CAP_TX WFDMA_INIT_SEQ
#endif
#define WFDMA_CAP_SEQ (WFDMA_CAP_TX + 1u)
_Static_assert(WFDMA_CAP_SEQ < WFDMA_TEST_COUNT, "capability query index must fit TX15");
#define WFDMA_CAP_PACKET 64u
#define WFDMA_CAP_COMMAND (WFDMA_TEST_COMMAND + 0x80u)
#define WFDMA_CAP_EVENT 0xecu
#define WFDMA_CAP_EVENT_HEADER 12u
#define WFDMA_CAP_LIST_HEADER 4u
#define WFDMA_CAP_TLV_HEADER 8u
#ifdef LAPIS_WIFI_CAP_CHECKPOINT_PROBE
#if !defined(LAPIS_WIFI_POST_SCAN_CAP_PROBE) || !defined(LAPIS_WIFI_SCAN_STOCK_TWO_FEATURES_PROBE) || !defined(LAPIS_WIFI_SCAN_FW_LOG_EARLY_PROBE)
#error "Capability checkpoint probe requires the complete post-scan baseline"
#endif
#define WFDMA_CHECK_SLOT 1u
#else
#define WFDMA_CHECK_SLOT 0u
#endif
#ifdef LAPIS_WIFI_STOCK_BSS0_NOTIFY_PROBE
#if !defined(LAPIS_WIFI_STOCK_STA_PS_PROBE) || !defined(LAPIS_WIFI_POST_SCAN_CAP_PROBE) || defined(LAPIS_WIFI_IDLE_CAP_CONTROL) || defined(LAPIS_WIFI_SCAN_BSS_PROBE)
#error "BSS 0 notify comparison requires the tested mode-2 scan path"
#endif
#define WFDMA_BSS0_NOTIFY_SLOT 1u
#else
#define WFDMA_BSS0_NOTIFY_SLOT 0u
#endif
#define WFDMA_BASIC_TX (WFDMA_CAP_SEQ + WFDMA_CHECK_SLOT)
#define WFDMA_BASIC_DIDX (WFDMA_BASIC_TX + 1u)

#if defined(LAPIS_WIFI_SCAN_DOMAIN_PROBE) && \
    (!defined(LAPIS_WIFI_BASIC_CONFIG_PROBE) || !defined(LAPIS_WIFI_SCAN_PROBE) || \
    !defined(LAPIS_WIFI_SCAN_POLL_RESET_PROBE) || defined(LAPIS_WIFI_SCAN_ACTIVE_PROBE) || \
    (defined(LAPIS_WIFI_SCAN_DIRECTED_PROBE) && !defined(LAPIS_WIFI_PHY_RESTORE_PROBE)) || \
    defined(LAPIS_WIFI_SCAN_BSS_PROBE))
#error "Domain probe requires Basic Config and a compatible scan with warm reset"
#endif
#if defined(LAPIS_WIFI_SCAN_NVRAM_PROBE) && !defined(LAPIS_WIFI_SCAN_DOMAIN_PROBE)
#error "NVRAM probe requires the stock domain commands"
#endif
#if defined(LAPIS_WIFI_SCAN_RF_POLICY_PROBE) && \
    (!defined(LAPIS_WIFI_SCAN_NVRAM_PROBE) || !defined(LAPIS_WIFI_SCAN_DIRECTED_PROBE))
#error "RF policy probe requires stock NVRAM and the directed scan"
#endif

static uint32_t wfdma_cap_tx_status, wfdma_cap_event_id, wfdma_cap_event_length;
static uint32_t wfdma_cap_tags;
static unsigned wfdma_cap_elements, wfdma_cap_rx_count;
static int wfdma_cap_sent, wfdma_cap_matched;
#ifdef LAPIS_WIFI_POST_SCAN_CAP_PROBE
#if !defined(LAPIS_WIFI_SCAN_POLL_RESET_PROBE) || !defined(LAPIS_WIFI_SCAN_RX_ACK_PROBE)
#error "Post-scan capability comparison requires the scan ACK baseline"
#endif
static unsigned wfdma_cap_expected_seq;
#endif

#if defined(LAPIS_WIFI_SCAN_FW_LOG_ENABLE_PROBE) && !defined(LAPIS_WIFI_SCAN_FW_LOG_PROBE)
#error "EnableDbgLog probe requires firmware log snapshots"
#endif
#ifdef LAPIS_WIFI_SCAN_PROBE
#define WFDMA_SCAN_CHANNEL 6u
#define WFDMA_SCAN_SEQ 4u
#define WFDMA_SCAN_PAYLOAD 1192u
#define WFDMA_SCAN_COMMAND (WFDMA_TEST_COMMAND + 0x140u)
#define WFDMA_BSS_ON_COMMAND (WFDMA_TEST_COMMAND + 0xc0u)
#define WFDMA_BSS_PAYLOAD 12u
#define WFDMA_SCAN_DWELL 180u
#define WFDMA_SCAN_TIMEOUT 1000u
#ifdef LAPIS_WIFI_SCAN_DOMAIN_PROBE
#define WFDMA_BSS_OFF_COMMAND (WFDMA_TEST_COMMAND + 0x7a0u)
#define WFDMA_DOMAIN_COMMAND (WFDMA_TEST_COMMAND + 0x640u)
#define WFDMA_DOMAIN_PAYLOAD 64u
#define WFDMA_DOMAIN_PACKET (64u + WFDMA_DOMAIN_PAYLOAD)
#ifdef LAPIS_WIFI_STOCK_RRM_PROBE
#if !defined(LAPIS_WIFI_CAP_CHECKPOINT_PROBE) || !defined(LAPIS_WIFI_SCAN_NVRAM_PROBE)
#error "Stock RRM probe requires the scan checkpoint baseline"
#endif
#define WFDMA_RRM_SLOT 1u
#else
#define WFDMA_RRM_SLOT 0u
#endif
#define WFDMA_RRM_TX (WFDMA_BASIC_DIDX + WFDMA_CHECK_SLOT)
#define WFDMA_DOMAIN_FIRST_TX (WFDMA_RRM_TX + WFDMA_RRM_SLOT)
#define WFDMA_DOMAIN_DIDX (WFDMA_DOMAIN_FIRST_TX + 2u)
#ifdef LAPIS_WIFI_SCAN_NVRAM_PROBE
#include "wifi_nvram_probe_data.h"
#define WFDMA_NVRAM_FRAME_COUNT (sizeof(wifi_nvram_chunk_sizes) / sizeof(wifi_nvram_chunk_sizes[0]))
#define WFDMA_NVRAM_FIRST_TX (WFDMA_DOMAIN_DIDX + WFDMA_CHECK_SLOT)
#define WFDMA_NVRAM_END_TX (WFDMA_NVRAM_FIRST_TX + WFDMA_NVRAM_FRAME_COUNT)
#ifdef LAPIS_WIFI_SCAN_RF_POLICY_PROBE
#include "wifi_rf_policy_probe_data.h"
#define WFDMA_POWER_PAYLOAD 1472u
#define WFDMA_POWER_FRAME_COUNT (sizeof(wifi_power_limits) / WFDMA_POWER_PAYLOAD)
_Static_assert(sizeof(wifi_dbdc_policy) == 36 &&
    sizeof(wifi_power_limits) == 9 * WFDMA_POWER_PAYLOAD,
    "RF policy must contain one DBDC setting and nine power-limit packets");
#define WFDMA_RF_POLICY_FIRST_TX (WFDMA_NVRAM_END_TX + WFDMA_CHECK_SLOT)
#define WFDMA_RF_POLICY_END_TX (WFDMA_RF_POLICY_FIRST_TX + 1u + WFDMA_POWER_FRAME_COUNT)
#define WFDMA_FEATURE_TX (WFDMA_RF_POLICY_END_TX + WFDMA_CHECK_SLOT)
#ifdef LAPIS_WIFI_SCAN_STOCK_TWO_FEATURES_PROBE
#if !defined(LAPIS_WIFI_SCAN_FW_LOG_EARLY_PROBE)
#error "Stock two-feature scan comparison requires the early logging baseline"
#endif
#ifdef LAPIS_WIFI_STOCK_BSS4_PROBE
#if !defined(LAPIS_WIFI_CAP_CHECKPOINT_PROBE) || !defined(LAPIS_WIFI_STOCK_RRM_PROBE)
#error "Stock temporary BSS 4 comparison requires the RRM baseline"
#endif
#define WFDMA_BSS4_COMMANDS 4u
#else
#define WFDMA_BSS4_COMMANDS 0u
#endif
#ifdef LAPIS_WIFI_STOCK_STA_PS_PROBE
#if !defined(LAPIS_WIFI_STOCK_BSS4_PROBE) || !defined(LAPIS_WIFI_SLEEPY_SCAN_DIAG)
#error "Mode-2 power profile A/B requires the BSS4 and sleepy diagnosis baseline"
#endif
#define WFDMA_STA_PS_SLOT 1u
#else
#define WFDMA_STA_PS_SLOT 0u
#endif
#define WFDMA_BSS4_FIRST_TX (WFDMA_FEATURE_TX + 1u + WFDMA_CHECK_SLOT)
#define WFDMA_BSS_ON_TX (WFDMA_BSS4_FIRST_TX + WFDMA_BSS4_COMMANDS + WFDMA_STA_PS_SLOT + WFDMA_BSS0_NOTIFY_SLOT)
#elif defined(LAPIS_WIFI_SCAN_FW_LOG_ENABLE_PROBE) && !defined(LAPIS_WIFI_SCAN_FW_LOG_EARLY_PROBE)
#define WFDMA_BSS_ON_TX (WFDMA_RF_POLICY_END_TX + 1u)
#else
#define WFDMA_BSS_ON_TX WFDMA_RF_POLICY_END_TX
#endif
#else
#define WFDMA_BSS_ON_TX WFDMA_NVRAM_END_TX
#endif
#else
#define WFDMA_BSS_ON_TX WFDMA_DOMAIN_DIDX
#endif
#else
#define WFDMA_BSS_OFF_COMMAND (WFDMA_TEST_COMMAND + 0x640u)
#ifdef LAPIS_WIFI_BASIC_CONFIG_PROBE
#define WFDMA_BSS_ON_TX WFDMA_BASIC_DIDX
#else
#define WFDMA_BSS_ON_TX WFDMA_CAP_SEQ
#endif
#endif
#if defined(LAPIS_WIFI_SCAN_DIRECTED_PROBE) || defined(LAPIS_WIFI_SCAN_DOMAIN_PROBE)
#define WFDMA_SCAN_BMC_WTBL 5u
#else
#define WFDMA_SCAN_BMC_WTBL 4u
#endif
#define WFDMA_SCAN_TX (WFDMA_BSS_ON_TX + 1u + WFDMA_CHECK_SLOT)
#define WFDMA_BSS_OFF_TX (WFDMA_SCAN_TX + 1u + WFDMA_BSS0_NOTIFY_SLOT)

_Static_assert(WFDMA_BSS_ON_COMMAND + 64 + WFDMA_BSS_PAYLOAD <= WFDMA_SCAN_COMMAND &&
    WFDMA_SCAN_COMMAND + 64 + WFDMA_SCAN_PAYLOAD <= WFDMA_BSS_OFF_COMMAND &&
    WFDMA_BSS_OFF_COMMAND + 64 + WFDMA_BSS_PAYLOAD <= WFDMA_TEST_BASE + WFDMA_RX_STRIDE,
    "scan command buffers must fit before the RX buffers");
#if defined(LAPIS_WIFI_SCAN_NVRAM_PROBE)
_Static_assert(WFDMA_SCAN_TX + 1 < 256, "command sequence must fit in the firmware header");
#elif defined(LAPIS_WIFI_SCAN_DOMAIN_PROBE)
_Static_assert(WFDMA_SCAN_TX + 1 < WFDMA_TEST_COUNT,
    "domain and scan commands must fit before TX15 wraps");
#else
_Static_assert(WFDMA_BSS_OFF_TX + 1 < WFDMA_TEST_COUNT,
    "scan commands must fit before TX15 wraps");
#endif

static uint8_t wfdma_scan_mac[6];
static uint32_t wfdma_scan_bss_tx, wfdma_scan_tx, wfdma_scan_stop_tx;
static uint32_t wfdma_scan_event, wfdma_scan_beacons;
static unsigned wfdma_scan_rx_count[4];
static int wfdma_scan_sent, wfdma_scan_event_seen;
#ifdef LAPIS_WIFI_SCAN_RX_LOG
static unsigned wfdma_scan_rx_logged;
#endif
#endif

static uint32_t wfdma_bytes_le32(const volatile uint8_t *bytes)
{
	return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
	    ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

#ifdef LAPIS_WIFI_CAP_MAC_CLASS_PROBE
#if !defined(LAPIS_WIFI_SCAN_PROBE) || !defined(LAPIS_WIFI_CAP_CHECKPOINT_PROBE)
#error "MAC classification requires the staged scan capability probe"
#endif
/* Diagnostic only. Never print, format, or hash any address bytes. */
static const char *wfdma_mac_class(const volatile uint8_t *addr, uint32_t len)
{
	if (!addr)
		return "missing";
	if (len < 6)
		return "short";
	uint8_t any = 0;
	for (unsigned i = 0; i < 6; i++)
		any |= addr[i];
	if (!any)
		return "all-zero";
	if (addr[0] & 1u)
		return "multicast";
	return (addr[0] & 2u) ? "local-unicast" : "global-unicast";
}
#endif

static void read_wfdma_capability(uintptr_t buffer, uint32_t length)
{
	if (length < WFDMA_RX_HEADER + WFDMA_CAP_EVENT_HEADER + WFDMA_CAP_LIST_HEADER ||
	    length > WFDMA_RX_BUFFER || ((read_status(buffer) >> 16) & 0x380f) != 0x3800)
		return;
	uintptr_t event = buffer + WFDMA_RX_HEADER;
	uint32_t id = read_status(event + 4);
	if ((id & 0xffu) != WFDMA_CAP_EVENT)
		return;
	wfdma_cap_event_id = id;
	uint32_t event_length = read_status(event) & 0xffffu;
	wfdma_cap_event_length = event_length;
#ifdef LAPIS_WIFI_POST_SCAN_CAP_PROBE
	const unsigned expected = wfdma_cap_expected_seq;
#else
	const unsigned expected = WFDMA_CAP_SEQ;
#endif
	if (((id >> 8) & 0xffu) != expected ||
	    event_length < WFDMA_CAP_EVENT_HEADER + WFDMA_CAP_LIST_HEADER ||
	    event_length > length - WFDMA_RX_HEADER)
		return;

	unsigned elements = read_status(event + WFDMA_CAP_EVENT_HEADER) & 0xffffu;
	unsigned remaining = event_length - WFDMA_CAP_EVENT_HEADER - WFDMA_CAP_LIST_HEADER;
	const volatile uint8_t *element = (const volatile uint8_t *)
	    (event + WFDMA_CAP_EVENT_HEADER + WFDMA_CAP_LIST_HEADER);
	uint32_t tags = 0;
#ifdef LAPIS_WIFI_SCAN_PROBE
	const volatile uint8_t *mac = 0;
#endif
#ifdef LAPIS_WIFI_CAP_MAC_CLASS_PROBE
	const volatile uint8_t *last_tag7 = 0;
	uint32_t tag7_len = 0, tag7_count = 0;
#endif
	if (!elements || elements > remaining / WFDMA_CAP_TLV_HEADER)
		return;
	for (unsigned i = 0; i < elements; i++) {
		if (remaining < WFDMA_CAP_TLV_HEADER)
			return;
		uint32_t tag = wfdma_bytes_le32(element);
		uint32_t body = wfdma_bytes_le32(element + 4);
		if (body > remaining - WFDMA_CAP_TLV_HEADER)
			return;
		if (tag < 32)
			tags |= 1u << tag;
#ifdef LAPIS_WIFI_SCAN_PROBE
		if (tag == 7 && body >= sizeof(wfdma_scan_mac))
			mac = element + WFDMA_CAP_TLV_HEADER;
#endif
#ifdef LAPIS_WIFI_CAP_MAC_CLASS_PROBE
		if (tag == 7) {
			last_tag7 = element + WFDMA_CAP_TLV_HEADER;
			tag7_len = body;
			tag7_count++;
		}
#endif
		remaining -= WFDMA_CAP_TLV_HEADER + body;
		element += WFDMA_CAP_TLV_HEADER + body;
	}
	wfdma_cap_elements = elements;
	wfdma_cap_tags = tags;
	wfdma_cap_matched = 1;
#ifdef LAPIS_WIFI_SCAN_PROBE
	if (mac)
		for (unsigned i = 0; i < sizeof(wfdma_scan_mac); i++)
			wfdma_scan_mac[i] = mac[i];
#endif
#ifdef LAPIS_WIFI_CAP_MAC_CLASS_PROBE
	con_hex2("LAPIS WIFI MAC diagnostic", "reply seq=", expected, " tag7 count=", tag7_count);
	con_hex2("LAPIS WIFI MAC diagnostic", "last tag7 body len=", tag7_len, 0, 0);
	con_str("LAPIS WIFI MAC diagnostic", wfdma_mac_class(last_tag7, tag7_len));
#endif
}

#ifdef LAPIS_WIFI_SCAN_PROBE
static void read_wfdma_scan_done(uintptr_t buffer, uint32_t length)
{
	if (length < WFDMA_RX_HEADER + 24 || length > WFDMA_RX_BUFFER ||
	    ((read_status(buffer) >> 16) & 0x380f) != 0x3800)
		return;
	uintptr_t event = buffer + WFDMA_RX_HEADER;
	uint32_t event_length = read_status(event) & 0xffffu;
	if ((read_status(event + 4) & 0xffu) != 0x0du || event_length < 24 ||
	    event_length > length - WFDMA_RX_HEADER || (read_status(event + 12) & 0xffu) != WFDMA_SCAN_SEQ)
		return;
	wfdma_scan_event = read_status(event + 16);
	wfdma_scan_beacons = read_status(event + 20);
	wfdma_scan_event_seen = 1;
}
#endif

#if defined(LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL) && !defined(LAPIS_WIFI_WM_LIVENESS_PROBE)
#error "The matched idle control requires WM liveness sampling"
#endif
#ifdef LAPIS_WIFI_WM_LIVENESS_PROBE
#if !defined(LAPIS_WIFI_WM_TIMELINE_PROBE) || !defined(LAPIS_WIFI_SLEEPY_SCAN_DIAG) || !defined(LAPIS_WIFI_SCAN_CCIF_ACK_ONCE_PROBE) || !defined(LAPIS_WIFI_STOCK_BSS0_NOTIFY_PROBE) || defined(LAPIS_WIFI_IDLE_CAP_CONTROL)
#error "WM liveness pair uses the tested comparison baseline"
#endif
#endif

#ifdef LAPIS_WIFI_SLEEPY_SCAN_DIAG
#if !defined(LAPIS_WIFI_HOST_OWN_PROBE) || !defined(LAPIS_WIFI_HOST_AIS_MAC_PROBE) || !defined(LAPIS_WIFI_SCAN_POLL_RESET_PROBE)
#error "Sleepy scan diagnosis requires the verified host AIS and ownership baseline"
#endif
/* Report only the verified stock SleepyNotify state byte, not the RX body. */
static int wfdma_sleepy_state(uintptr_t buffer, uint32_t length)
{
	if (length < WFDMA_RX_HEADER + WFDMA_CAP_EVENT_HEADER + 1u ||
	    length > WFDMA_RX_BUFFER || ((read_status(buffer) >> 16) & 0x380f) != 0x3800)
		return -1;
	uintptr_t event = buffer + WFDMA_RX_HEADER;
	uint32_t event_length = read_status(event) & 0xffffu;
	if (event_length < WFDMA_CAP_EVENT_HEADER + 1u || event_length > length - WFDMA_RX_HEADER ||
	    (read_status(event + 4) & 0xffu) != 0x07u)
		return -1;
	return *(const volatile uint8_t *)(event + WFDMA_CAP_EVENT_HEADER);
}

/* phase: 0 prior to CID 0x03 doorbell, 1 during wait, 2 after wait. */
static unsigned wfdma_sleepy_phase, wfdma_sleepy_seen;
#ifdef LAPIS_WIFI_SCAN_CCIF_LOG_DIAG
/* Compare status with the primary producer. No CCIF ACK or reader write. */
static void wfdma_scan_ccif_snapshot(unsigned seconds)
{
	_Static_assert(WLAN_CCIF_STATUS_OFFSET + 4u <= WLAN_CCIF_AP_SIZE,
	    "CCIF status must be inside the verified Wi-Fi aperture");
	if (!wlan_ccif_aperture_valid) {
		if (!seconds)
			con_str("LAPIS WIFI CCIF log diag", "Skipped: Wi-Fi FDT aperture mismatch");
		return;
	}

	uint32_t status = read_status(WLAN_CCIF_AP_BASE + WLAN_CCIF_STATUS_OFFSET);
	con_hex2("LAPIS WIFI CCIF log diag", "elapsed_s=", seconds, " status=", status);
	con_str("LAPIS WIFI CCIF log diag", !wlan_status_valid(status) ? "status unreadable" :
	    (status & 1u) ? "log bit 0 set" : "log bit 0 clear");
	const uintptr_t log = CONNSYS_EMI_BASE + 0xb00000u;
	if (read_status(log) == 0x40u && read_status(log + 4u) == 0x20000u) {
		uint32_t producer = read_status(log + 0x44u);
		if (producer < 0x20000u) {
			con_hex("LAPIS WIFI CCIF log diag primary producer", producer);
			return;
		}
	}
	con_str("LAPIS WIFI CCIF log diag", "primary producer unreadable");
}
#endif

#ifdef LAPIS_WIFI_SCAN_CCIF_ACK_ONCE_PROBE
#if !defined(LAPIS_WIFI_SCAN_CCIF_LOG_DIAG)
#error "CCIF log acknowledgment must use the checked read-only diagnostic baseline"
#endif
/* One isolated write matching the observed stock bit-0 ACK.
 * Other statuses, including mixed bits, intentionally do not qualify. */
static void wfdma_ack_ccif_log_once(void)
{
	static unsigned acknowledged;
	const uintptr_t status_addr = WLAN_CCIF_AP_BASE + WLAN_CCIF_STATUS_OFFSET;
	const uintptr_t ack_addr = status_addr + 4u;
	_Static_assert(WLAN_CCIF_STATUS_OFFSET + 8u <= WLAN_CCIF_AP_SIZE,
	    "CCIF ACK must be inside the verified Wi-Fi aperture");
	if (!wlan_ccif_aperture_valid || acknowledged)
		return;
	const uint32_t status = read_status(status_addr);
	if (status != 1u) {
		con_hex("LAPIS WIFI CCIF log ACK skipped status", status);
		return;
	}

	acknowledged = 1;
	write_control(ack_addr, 1u);
	__asm__ volatile("dsb sy" ::: "memory");
	const uint32_t after = read_status(status_addr);
	con_hex2("LAPIS WIFI CCIF log ACK", "before=", status, " after=", after);
}
#endif

static void wfdma_sleepy_owner_snapshot(const char *phase, unsigned seconds)
{
	uint32_t raw = read_status(WFSYS_BAND0_LPCTL);
	con_str("LAPIS WIFI sleep diag", phase);
	con_hex2("LAPIS WIFI sleep diag", "elapsed_s=", seconds, " LPCTL=", raw);
	con_str("LAPIS WIFI sleep diag", !wlan_status_valid(raw) ? "owner: unreadable" :
	    (raw & WFSYS_FW_OWN_STATE) ? "owner: firmware" : "owner: host");
#ifdef LAPIS_WIFI_SCAN_CCIF_LOG_DIAG
	wfdma_scan_ccif_snapshot(seconds);
#endif
#ifdef LAPIS_WIFI_WM_LIVENESS_PROBE
	con_hex2("LAPIS WIFI WM liveness", "elapsed_s=", seconds, " PC=", read_status(WFSYS_PC_LOG));
	con_hex2("LAPIS WIFI WM liveness", "MON=", read_status(WFSYS_MON_OUTPUT),
	    " ROM=", read_status(WFSYS_ROM_INDEX));
#endif
}
#endif

static unsigned replenish_wfdma_rx(unsigned ring, unsigned *next)
{
	unsigned count;
	for (count = 0; count < WFDMA_TEST_COUNT; count++) {
		unsigned index = *next;
		uintptr_t desc = WFDMA_TEST_RX + (ring * WFDMA_TEST_COUNT + index) * 16;
		uint32_t status = read_status(desc + 4);
		if (!(status & WFDMA_DESC_DONE))
			break;
		__asm__ volatile("dsb sy" ::: "memory");
		uintptr_t buffer = wfdma_rx_buffer(ring, index);
#ifdef LAPIS_WIFI_SCAN_RX_LOG
		if (wfdma_scan_sent && !wfdma_scan_event_seen &&
		    wfdma_scan_rx_logged < 8) {
			uintptr_t ev = buffer + WFDMA_RX_HEADER;
			con_hex2("LAPIS WIFI scan RX", "ring=", ring,
			    " id=", read_status(ev + 4) & 0xffu);
			con_hex2("LAPIS WIFI scan RX", "len=", read_status(ev) & 0xffffu,
			    " seq=", read_status(ev + 12) & 0xffu);
			wfdma_scan_rx_logged++;
		}
#endif
		if (ring == 2) {
#ifdef LAPIS_WIFI_SLEEPY_SCAN_DIAG
			int sleepy = wfdma_sleepy_state(buffer, (status >> 16) & 0x3fffu);
			if (sleepy >= 0 && ++wfdma_sleepy_seen <= 8u) {
				uint32_t raw = read_status(WFSYS_BAND0_LPCTL);
				con_hex2("LAPIS WIFI sleep diag", "event 0x07 state=", (unsigned)sleepy,
				    " phase=", wfdma_sleepy_phase);
				con_hex("LAPIS WIFI sleep diag event LPCTL", raw);
			}
#endif
			if (wfdma_cap_sent && !wfdma_cap_matched)
				read_wfdma_capability(buffer, (status >> 16) & 0x3fffu);
#ifdef LAPIS_WIFI_SCAN_PROBE
			if (wfdma_scan_sent && !wfdma_scan_event_seen)
				read_wfdma_scan_done(buffer, (status >> 16) & 0x3fffu);
#endif
		}
		volatile uint32_t *words = (volatile uint32_t *)desc;
		words[0] = (uint32_t)buffer;
		words[2] = 0;
		/* Preserve the descriptor's hardware metadata and clear DDONE. */
		words[1] = (status & ~(WFDMA_DESC_DONE | 0x3fff0000u)) | (WFDMA_RX_BUFFER << 16);
		__asm__ volatile("dsb sy" ::: "memory");
		write_control(WFDMA_RX0 + ring * 16 + 8, index);
		*next = (index + 1) % WFDMA_TEST_COUNT;
	}
	return count;
}

#ifdef LAPIS_WIFI_SCAN_DISPATCH_RX_PROBE
_Static_assert(WFDMA_RX_RINGS * WFDMA_TEST_COUNT <= 64, "RX snapshot must fit in its bitmap");

#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_WORD_PROBE
#define WM_ENTRY_WORD_OFFSET 0x68fc1cu
_Static_assert(WM_ENTRY_WORD_OFFSET + sizeof(uint32_t) <= CONNSYS_EMI_SIZE,
    "WM entry word must fit in CONNSYS EMI");

static void wfdma_log_wm_entry_word(const char *phase)
{
	/* DMA setup validated the CONNSYS reservation and disabled-cache handoff. */
	ps_puts("LAPIS WIFI WM entry word ");
	ps_puts(phase);
	ps_puts(" before read\n");
	uint32_t value = read_status(CONNSYS_EMI_BASE + WM_ENTRY_WORD_OFFSET);
	ps_puts("LAPIS WIFI WM entry word ");
	ps_puts(phase);
	ps_puts(" returned=");
	ps_hex(value, 8);
	ps_puts("\n");
}
#endif

#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_CALLER_PROBE
/* Same host CSR selectors as the soc7_0 driver's N10 core register dump. */
static void wfdma_log_wm_core(void)
{
	const uintptr_t data_reg = 0x18023608UL;
	const uintptr_t index_reg = 0x18023614UL;
	const uintptr_t select_reg = 0x18023620UL;
	uint32_t saved_index = read_status(index_reg);
	uint32_t saved_select = read_status(select_reg);
	if (saved_index == UINT32_MAX || saved_select == UINT32_MAX) {
		ps_puts("LAPIS WIFI WM core selectors unavailable\n");
		return;
	}
	for (uint32_t selector = 0; selector < 38; selector++) {
		ps_puts("LAPIS WIFI WM core selector=");
		ps_hex(selector, 2);
		ps_puts(" before read\n");
		write_control(select_reg, selector);
		write_control(index_reg, (saved_index & ~0x3fu) | 0x3fu);
		uint32_t value = read_status(data_reg);
		ps_puts("LAPIS WIFI WM core value=");
		ps_hex(value, 8);
		ps_puts("\n");
	}
	write_control(select_reg, saved_select);
	write_control(index_reg, saved_index);
	if (read_status(select_reg) == saved_select && (read_status(index_reg) & 0x3fu) == (saved_index & 0x3fu))
		ps_puts("LAPIS WIFI WM core selectors restored\n");
	else
		ps_puts("LAPIS WIFI WM core selector restore unverified\n");
}
#endif

#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_EXCEPTION_PROBE
#define WM_COREDUMP_OFFSET 0xb30000u
#define WM_COREDUMP_HEADER_BYTES 0x8cu
_Static_assert(WM_COREDUMP_OFFSET + WM_COREDUMP_HEADER_BYTES <= CONNSYS_EMI_SIZE,
    "WM crash header must fit in CONNSYS EMI");

#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_LR_PROBE
/* soc7_0_DumpPcLrLog uses the host CSR GPR log mux for link history. */
static void wfdma_log_wm_link_history(void)
{
	const uintptr_t mode = 0x18023604UL;
	const uintptr_t data = 0x18023608UL;
	const uintptr_t index = 0x18023614UL;
	uint32_t saved_mode = read_status(mode);
	uint32_t saved_index = read_status(index);
	if (!wlan_status_valid(saved_mode) || !wlan_status_valid(saved_index)) {
		con_str("WM LR", "History mux unavailable");
		return;
	}

	write_control(mode, saved_mode & ~6u);
	if (!(read_status(mode) & 6u)) {
		uint32_t page = saved_index & ~0x3fu;
		write_control(index, page | 0x3fu);
		con_hex2("WM LR", "HEAD=", (read_status(data) >> 17) & 31u, 0, 0);
		for (uint32_t slot = 0; slot < 32u; slot++) {
			write_control(index, page | slot);
			ps_puts("LAPIS WIFI WM LR slot=");
			ps_hex(slot, 2);
			ps_puts(" before read\n");
			uint32_t value = read_status(data);
			ps_puts("LAPIS WIFI WM LR value=");
			ps_hex(value, 8);
			ps_puts("\n");
		}
	} else {
		con_str("WM LR", "History mux did not latch");
	}
	write_control(index, saved_index);
	write_control(mode, saved_mode);
	if (read_status(index) == saved_index && read_status(mode) == saved_mode)
		con_str("WM LR", "History mux restored");
	else
		con_str("WM LR", "Restore unverified");
}
#endif

static void wfdma_show_wm_exception(uint32_t pc)
{
	const uintptr_t base = CONNSYS_EMI_BASE + WM_COREDUMP_OFFSET;
	con_clear(BLUE);
	con_str("LAPIS", "WLAN exception report");
	con_hex2("WM", "PC=", pc, 0, 0);
#ifdef LAPIS_WIFI_SCAN_DISPATCH_NO_RESUME_PROBE
	con_str("Scan", "BSS resume omitted");
#endif
	con_str("Dump", "Reading header");
	con_hex2("Dump", "state=", read_status(base + 4u), 0, 0);
	con_hex2("Dump", "ITYPE=", read_status(base + 0x80u), 0, 0);
	con_hex2("Dump", "IPC=", read_status(base + 0x84u), 0, 0);
	con_hex2("Dump", "EVA=", read_status(base + 0x88u), 0, 0);
#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_LR_PROBE
	if (pc >= 0xf03848b0u && pc <= 0xf03848c0u) {
		con_str("WM LR", "Reading link history");
		wfdma_log_wm_link_history();
	}
#endif
#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_BUS_PROBE
	con_str("Bus", "Reading WM timeout latches");
	log_wfsys_bus_status("BusStop");
#endif
#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_SRAM_PROBE
	/* soc7_0's AXI table maps WM 0x00400000 to WLAN aperture + 0x480000.
	 * The exception formatter writes a second copy there before writing EMI. */
	const uintptr_t sram = WLAN_CCIF_AP_BASE + 0x482c80u;
	_Static_assert(0x482c80u + 12u <= WLAN_CCIF_AP_SIZE, "WM SRAM outside WLAN aperture");
	if (wlan_ccif_aperture_valid) {
		con_str("SRAM", "Reading WM exception copy");
		con_hex2("SRAM", "ITYPE=", read_status(sram), 0, 0);
		con_hex2("SRAM", "IPC=", read_status(sram + 4u), 0, 0);
		con_hex2("SRAM", "EVA=", read_status(sram + 8u), 0, 0);
	} else {
		con_str("SRAM", "WLAN aperture not verified");
	}
#endif
#if defined(LAPIS_WIFI_SCAN_DISPATCH_WM_SRAM_PROBE) || defined(LAPIS_WIFI_SCAN_DISPATCH_WM_SCRATCH_PROBE)
	/* The exception handler saves these fields before formatting the dump. */
	const uintptr_t scratch = CONNSYS_EMI_BASE + 0x68ef84u;
	_Static_assert(0x68ef84u + 12u <= CONNSYS_EMI_SIZE, "WM scratch outside EMI");
	con_str("Scratch", "Reading WM handler fields");
	con_hex2("Scratch", "ITYPE=", read_status(scratch), 0, 0);
	con_hex2("Scratch", "IPC=", read_status(scratch + 4u), 0, 0);
	con_hex2("Scratch", "EVA=", read_status(scratch + 8u), 0, 0);
#endif
#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_SCRATCH_PROBE
	/* A nested exception is saved in the three preceding slots below the stamp. */
	const uintptr_t nested = CONNSYS_EMI_BASE + 0x68ef74u;
	con_str("Nested", "Reading WM handler fields");
	con_hex2("Nested", "ITYPE=", read_status(nested), 0, 0);
	con_hex2("Nested", "IPC=", read_status(nested + 4u), 0, 0);
	con_hex2("Nested", "EVA=", read_status(nested + 8u), 0, 0);
#endif
	con_str("LAPIS", "Android reboot in 20 seconds");
	/* Console lines also go to pstore. Keep a visible copy for the handset. */
	uint64_t frequency;
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frequency));
	uint64_t start = ticks();
	while (ticks() - start < frequency * 20u)
		__asm__ volatile("yield");
}
#endif

static uint64_t wfdma_rx_completed(void)
{
	uint64_t completed = 0;
	for (unsigned i = 0; i < WFDMA_RX_RINGS * WFDMA_TEST_COUNT; i++) {
		if (read_status(WFDMA_TEST_RX + i * 16 + 4) & WFDMA_DESC_DONE)
			completed |= 1ULL << i;
	}
	return completed;
}

static void wfdma_observe_scan_rx(uint64_t before)
{
	uint64_t frequency;
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frequency));
	uint64_t start = ticks();
	uint64_t after;
#ifdef LAPIS_WIFI_SCAN_DISPATCH_PC_SAMPLES_PROBE
	unsigned sample = 0;
#endif
	do {
		after = wfdma_rx_completed() & ~before;
#ifdef LAPIS_WIFI_SCAN_DISPATCH_PC_SAMPLES_PROBE
		if (sample < 12 && ticks() - start >= frequency * sample / 4) {
			ps_puts("LAPIS WIFI dispatch WM sample ms=");
			ps_hex(sample * 250u, 4);
			ps_puts(" before read\n");
			uint32_t pc = read_status(WFSYS_PC_LOG);
			ps_puts("LAPIS WIFI dispatch WM sample returned=");
			ps_hex(pc, 8);
			ps_puts("\n");
			sample++;
		}
#endif
	} while (ticks() - start < frequency * 3);

	ps_puts("LAPIS WIFI dispatch RX occupied at submit=");
	ps_hex(before, 16);
	ps_puts("\nLAPIS WIFI dispatch RX newly completed=");
	ps_hex(after, 16);
	ps_puts("\n");
	__asm__ volatile("dsb sy" ::: "memory");
	for (unsigned i = 0; i < WFDMA_RX_RINGS * WFDMA_TEST_COUNT; i++) {
		if (!(after & (1ULL << i)))
			continue;
		unsigned ring = i / WFDMA_TEST_COUNT, slot = i % WFDMA_TEST_COUNT;
		uintptr_t buffer = wfdma_rx_buffer(ring, slot);
		uint32_t status = read_status(WFDMA_TEST_RX + i * 16 + 4);
		uint32_t length = (status >> 16) & 0x3fffu;
		ps_puts("LAPIS WIFI dispatch RX ring=");
		ps_hex(ring, 2);
		ps_puts(" slot=");
		ps_hex(slot, 2);
		ps_puts(" length=");
		ps_hex(length, 4);
		if (length >= WFDMA_RX_HEADER + 16 && length <= WFDMA_RX_BUFFER &&
		    ((read_status(buffer) >> 16) & 0x380fu) == 0x3800u) {
			uintptr_t event = buffer + WFDMA_RX_HEADER;
			ps_puts(" event=");
			ps_hex(read_status(event + 4) & 0xffu, 2);
			ps_puts(" sequence=");
			ps_hex(read_status(event + 12) & 0xffu, 2);
#if defined(LAPIS_WIFI_SLEEPY_SCAN_DIAG) && defined(LAPIS_WIFI_SCAN_DISPATCH_RESUME_PROBE)
			int sleepy = wfdma_sleepy_state(buffer, length);
			if (sleepy >= 0) {
				ps_puts(" sleepy=");
				ps_hex((unsigned)sleepy, 2);
			}
#endif
			read_wfdma_scan_done(buffer, length);
		}
		ps_puts("\n");
	}
	if (wfdma_scan_event_seen) {
		ps_puts("LAPIS WIFI dispatch RX matched SCAN_DONE state=");
		ps_hex(wfdma_scan_event, 8);
		ps_puts(" beacons=");
		ps_hex(wfdma_scan_beacons, 8);
		ps_puts("\n");
	}
#ifdef LAPIS_WIFI_SCAN_DISPATCH_PC_PROBE
	ps_puts("LAPIS WIFI dispatch before WM PC read\n");
	uint32_t pc = read_status(WFSYS_PC_LOG);
	ps_puts("LAPIS WIFI dispatch WM PC read returned=");
	ps_hex(pc, 8);
	ps_puts("\n");
#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_WORD_PROBE
	wfdma_log_wm_entry_word("post-window");
#endif
#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_CALLER_PROBE
	if (pc >= 0xf03848b0u && pc <= 0xf03848c0u)
		wfdma_log_wm_core();
#endif
#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_EXCEPTION_PROBE
	wfdma_show_wm_exception(pc);
#endif
#endif
}
#endif

#if defined(LAPIS_WIFI_BASIC_CONFIG_PROBE) || defined(LAPIS_WIFI_SCAN_PROBE)
#ifdef LAPIS_WIFI_SCAN_DISPATCH_RESUME_PROBE
static int wfdma_dispatch_resume(unsigned command_index, uint64_t scan_start);
#endif

static volatile uint32_t *wfdma_submit_set(uint32_t buffer, unsigned command_index,
    uint8_t command, uint32_t payload_size)
{
#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_WORD_PROBE
	if (command == 0x03)
		wfdma_log_wm_entry_word("pre-submit");
#endif
#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_BUS_PROBE
	if (command == 0x03)
		log_wfsys_bus_status("BusBase");
#endif
#ifdef LAPIS_WIFI_SCAN_DISPATCH_PC_IDLE_PROBE
	if (command == 0x03) {
		uint64_t before = wfdma_rx_completed();
		ps_puts("LAPIS WIFI dispatch idle control; CID 0x03 not submitted\n");
		if (wfdma_dispatch_resume(command_index, ticks()))
			wfdma_observe_scan_rx(before);
		ps_puts("LAPIS WIFI dispatch RX checkpoint warm reset\n");
		dual_reboot();
	}
#endif
#ifdef LAPIS_WIFI_BEFORE_SCAN_RESET_PROBE
	/* Stop before writing the CID 0x03 header, descriptor or doorbell. */
	if (command == 0x03) {
		con_str("LAPIS WIFI pre-scan", "CID 0x03 submit boundary reached; not submitted");
		con_str("LAPIS WIFI pre-scan", "warm reset to Android");
		__asm__ volatile("dsb sy" ::: "memory");
		dual_reboot();
	}
#endif
	uint32_t length = 64 + payload_size;
	volatile uint32_t *cmd = (volatile uint32_t *)(uintptr_t)buffer;
	cmd[0] = 0x01000000u | length;
	cmd[1] = 0x00010000u;
	cmd[8] = length - 32;
#if defined(LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL) || defined(LAPIS_WIFI_SCAN_DISPATCH_PC_IDLE_PROBE)
	/* Compact the physical TX slot after omitting CID 0x03 but retain
	 * the resume command's wire sequence for the matched comparison. */
	const unsigned seq = command_index + 1u +
	    (command == 0x58 && command_index == WFDMA_SCAN_TX);
	cmd[9] = (seq << 24) | 0x0001a000u | command;
#else
	cmd[9] = ((command_index + 1) << 24) | 0x0001a000u | command;
#endif
	unsigned slot = command_index % WFDMA_TEST_COUNT;
	volatile uint32_t *tx = (volatile uint32_t *)(uintptr_t)(WFDMA_TEST_TX + slot * 16);
	tx[0] = buffer;
	tx[1] = WFDMA_DESC_LAST | (length << 16);
	__asm__ volatile("dsb sy" ::: "memory");
#ifdef LAPIS_WIFI_SCAN_DISPATCH_RX_PROBE
	uint64_t rx_before = command == 0x03 ? wfdma_rx_completed() : 0;
#endif
#ifdef LAPIS_WIFI_AFTER_SCAN_RESET_PROBE
	if (command == 0x03)
		ps_puts("LAPIS WIFI dispatch CID 0x03 descriptor prepared; writing doorbell\n");
#endif
	write_control(WFDMA_TX15 + 8, (slot + 1) % WFDMA_TEST_COUNT);
#ifdef LAPIS_WIFI_AFTER_SCAN_RESET_PROBE
	if (command == 0x03) {
#ifdef LAPIS_WIFI_SCAN_DISPATCH_RESUME_PROBE
		uint64_t scan_start = ticks();
#endif
#ifdef LAPIS_WIFI_SCAN_DISPATCH_TX_PROBE
		ps_puts("LAPIS WIFI dispatch CID 0x03 doorbell write returned; checking TX descriptor\n");
		wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 100);
		ps_puts("LAPIS WIFI dispatch CID 0x03 TX descriptor=");
		ps_hex(tx[1], 8);
#ifdef LAPIS_WIFI_SCAN_DISPATCH_RX_PROBE
		ps_puts("\n");
		if ((tx[1] & WFDMA_DESC_DONE)
#ifdef LAPIS_WIFI_SCAN_DISPATCH_RESUME_PROBE
		    && wfdma_dispatch_resume(command_index + 1u, scan_start)
#endif
		)
			wfdma_observe_scan_rx(rx_before);
		ps_puts("LAPIS WIFI dispatch RX checkpoint warm reset\n");
#else
		ps_puts("; warm reset\n");
#endif
#else
		ps_puts("LAPIS WIFI dispatch CID 0x03 doorbell write returned; warm reset\n");
#endif
		dual_reboot();
	}
#endif
	return tx;
}
#endif

#ifdef LAPIS_WIFI_BASIC_CONFIG_PROBE
#define WFDMA_BASIC_PAYLOAD 12u
#ifdef LAPIS_WIFI_SCAN_DOMAIN_PROBE
#define WFDMA_BASIC_COMMAND (WFDMA_TEST_COMMAND + 0x740u)
_Static_assert(WFDMA_SCAN_COMMAND + 64 + WFDMA_SCAN_PAYLOAD <= WFDMA_DOMAIN_COMMAND &&
    WFDMA_DOMAIN_COMMAND + 2 * WFDMA_DOMAIN_PACKET <= WFDMA_BASIC_COMMAND &&
    WFDMA_BASIC_COMMAND + 64 + WFDMA_BASIC_PAYLOAD <= WFDMA_BSS_OFF_COMMAND,
    "domain and Basic Config commands must fit between scan and BSS stop");
#elif defined(LAPIS_WIFI_SCAN_PROBE)
#define WFDMA_BASIC_COMMAND (WFDMA_TEST_COMMAND + 0x6c0u)
_Static_assert(WFDMA_BSS_OFF_COMMAND + 64 + WFDMA_BSS_PAYLOAD <= WFDMA_BASIC_COMMAND,
    "Basic Config must follow the scan command buffers");
#else
#define WFDMA_BASIC_COMMAND (WFDMA_CAP_COMMAND + WFDMA_CAP_PACKET)
#endif
_Static_assert(WFDMA_BASIC_COMMAND + 64 + WFDMA_BASIC_PAYLOAD <=
    WFDMA_TEST_BASE + WFDMA_RX_STRIDE, "Basic Config must fit before RX buffers");

static uint32_t wfdma_basic_tx, wfdma_basic_didx;
static int wfdma_basic_sent;

static void probe_wfdma_basic_config(void)
{
	if (!wfdma_cap_matched || !(wfdma_cap_tx_status & WFDMA_DESC_DONE) ||
	    !wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, WFDMA_BASIC_TX % WFDMA_TEST_COUNT, 100))
		return;

	volatile uint32_t *payload = (volatile uint32_t *)(uintptr_t)(WFDMA_BASIC_COMMAND + 64);
	/* Stock OS4.0.11.0.XPPMIXM Basic Config from wlanUpdateBasicConfig. */
	payload[0] = 0;
	payload[1] = 0x00070007u;
	payload[2] = 0;
	con_str("LAPIS WIFI basic config", "Submitting CID 0x02");
	volatile uint32_t *tx = wfdma_submit_set(WFDMA_BASIC_COMMAND, WFDMA_BASIC_TX, 0x02,
	    WFDMA_BASIC_PAYLOAD);
	wfdma_basic_sent = 1;
	wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 1000);
	wfdma_basic_tx = tx[1];
	if (wfdma_basic_tx & WFDMA_DESC_DONE)
		wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, WFDMA_BASIC_DIDX, 100);
	wfdma_basic_didx = read_status(WFDMA_TX15 + 12);
}

static void report_wfdma_basic_config(void)
{
	const char *status = "TX incomplete";
	if (!wfdma_basic_sent)
		status = "Skipped: capability or TX15 not ready";
	else if ((wfdma_basic_tx & WFDMA_DESC_DONE) && wfdma_basic_didx == WFDMA_BASIC_DIDX)
		status = "TX complete";
	con_str("LAPIS WIFI basic config", status);
	con_hex2("LAPIS WIFI basic config", "TX=", wfdma_basic_tx, " DIDX=", wfdma_basic_didx);
}
#endif

#ifdef LAPIS_WIFI_SCAN_DOMAIN_PROBE
static int probe_wfdma_domain(void)
{
	/* The two CID 0x0f packets captured after the stock country update. */
	static const uint64_t domain[2][8] = {
		{ 0x101015100014547ULL, 0x0e01015200000000ULL,
		  0x2404027300000000ULL, 0x3404027600000000ULL,
		  0x6404027900000004ULL, 0x9504027d0000000cULL, 0, 0x100000000ULL },
		{ 0x101015100004547ULL, 0x240402730000000dULL,
		  0x3404027600000004ULL, 0x0000007900000004ULL,
		  0x0000007d00000000ULL, 0, 0, 0x100000000ULL },
	};

	for (unsigned i = 0; i < 2; i++) {
		unsigned slot = WFDMA_DOMAIN_FIRST_TX + i;
		uint32_t buffer = WFDMA_DOMAIN_COMMAND + i * WFDMA_DOMAIN_PACKET;
		volatile uint64_t *payload = (volatile uint64_t *)(uintptr_t)(buffer + 64);
		for (unsigned j = 0; j < WFDMA_DOMAIN_PAYLOAD / sizeof(*payload); j++)
			payload[j] = domain[i][j];

		const char *label = i == 0 ? "LAPIS WIFI passive domain" : "LAPIS WIFI channel domain";
		con_str(label, "Submitting CID 0x0f");
		volatile uint32_t *tx = wfdma_submit_set(buffer, slot, 0x0f, WFDMA_DOMAIN_PAYLOAD);
#ifdef LAPIS_WIFI_SCAN_FW_LOG_EARLY_PROBE
		const unsigned expected = (slot + 1) % WFDMA_TEST_COUNT;
#else
		const unsigned expected = slot + 1;
#endif
		int done = wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 1000) &&
		    wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, expected, 100);
		con_hex2(label, "TX=", tx[1], " DIDX=", read_status(WFDMA_TX15 + 12));
		if (!done) {
			con_str(label, "TX incomplete; skipping scan");
			return 0;
		}
	}
	return 1;
}
#endif

#ifdef LAPIS_WIFI_SCAN_NVRAM_PROBE
#define WFDMA_NVRAM_PAYLOAD 1500u
#define WFDMA_NVRAM_RX_TAIL 0x940u
_Static_assert(WFDMA_NVRAM_RX_TAIL >= WFDMA_RX_BUFFER &&
    WFDMA_NVRAM_RX_TAIL + 64 + WFDMA_NVRAM_PAYLOAD <= WFDMA_RX_STRIDE,
    "NVRAM packet must fit outside the last RX DMA buffer");

static uint32_t wfdma_aux_buffer(void)
{
	/* This tail is inside the reserved scratch range, beyond the programmed RX length. */
	return wfdma_rx_buffer(WFDMA_RX_RINGS - 1, WFDMA_TEST_COUNT - 1) + WFDMA_NVRAM_RX_TAIL;
}

#ifdef LAPIS_WIFI_SCAN_DISPATCH_RESUME_PROBE
static int wfdma_dispatch_resume(unsigned command_index, uint64_t scan_start)
{
#ifdef LAPIS_WIFI_SCAN_DISPATCH_NO_RESUME_PROBE
	(void)command_index;
	(void)scan_start;
	ps_puts("LAPIS WIFI dispatch BSS resume omitted\n");
	return 1;
#else
	uint64_t frequency;
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frequency));
	uint32_t buffer = wfdma_aux_buffer();
	/* Stock BSS 0 resume payload: the same 68-byte notification with suspend clear. */
	volatile uint32_t *packet = (volatile uint32_t *)(uintptr_t)buffer;
	for (unsigned i = 0; i < (64 + 68) / sizeof(*packet); i++)
		packet[i] = 0;
	while (ticks() - scan_start < frequency * 29u / 1000u)
		;
#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_BUS_PROBE
	uint32_t pc_before_resume = read_status(WFSYS_PC_LOG);
#endif
	/* CID 0x58 follows the common path without entering its scan checkpoint. */
	volatile uint32_t *tx = wfdma_submit_set(buffer, command_index, 0x58, 68);
	int done = wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 100);
	ps_puts("LAPIS WIFI dispatch BSS 0 resume TX descriptor=");
	ps_hex(tx[1], 8);
	ps_puts("\n");
#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_BUS_PROBE
	ps_puts("LAPIS WIFI WM PC before BSS resume=");
	ps_hex(pc_before_resume, 8);
	ps_puts("\n");
#endif
	return done;
#endif
}
#endif

static int probe_wfdma_nvram(unsigned *next_event)
{
	uint32_t buffer = wfdma_aux_buffer();
	volatile uint8_t *payload = (volatile uint8_t *)(uintptr_t)(buffer + 64);
	unsigned offset = 0;

	con_hex("LAPIS WIFI NVRAM frame count", WFDMA_NVRAM_FRAME_COUNT);
	for (unsigned i = 0; i < WFDMA_NVRAM_FRAME_COUNT; i++) {
		unsigned used = wifi_nvram_chunk_sizes[i];
		if (!used || used > WFDMA_NVRAM_PAYLOAD || offset + used > sizeof(wifi_nvram_data)) {
			con_hex("LAPIS WIFI NVRAM invalid frame", i);
			return 0;
		}
		for (unsigned j = 0; j < used; j++)
			payload[j] = wifi_nvram_data[offset + j];
		for (unsigned j = used; j < WFDMA_NVRAM_PAYLOAD; j++)
			payload[j] = 0;
		offset += used;

		unsigned command_index = WFDMA_NVRAM_FIRST_TX + i;
		unsigned didx = (command_index + 1) % WFDMA_TEST_COUNT;
		volatile uint32_t *tx = wfdma_submit_set(buffer, command_index, 0x48, WFDMA_NVRAM_PAYLOAD);
		if (!wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 1000) ||
		    !wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, didx, 100)) {
			con_hex2("LAPIS WIFI NVRAM", "failed frame=", i, " TX=", tx[1]);
			con_hex("LAPIS WIFI NVRAM DIDX", read_status(WFDMA_TX15 + 12));
			return 0;
		}
		replenish_wfdma_rx(2, next_event);
	}

	con_hex2("LAPIS WIFI NVRAM", "bytes sent=", offset, " DIDX=", read_status(WFDMA_TX15 + 12));
	return offset == sizeof(wifi_nvram_data);
}
#endif

#ifdef LAPIS_WIFI_STOCK_RRM_PROBE
#include "wifi_stock_rrm.h"
static int probe_wfdma_rrm(unsigned *next_event)
{
	const unsigned index = WFDMA_RRM_TX;
	const unsigned slot = index % WFDMA_TEST_COUNT;
	uint32_t buffer = wfdma_aux_buffer();
	volatile uint8_t *payload = (volatile uint8_t *)(uintptr_t)(buffer + 64u);
	_Static_assert(sizeof(wifi_stock_rrm) == 44u &&
	    sizeof(wifi_stock_rrm) <= WFDMA_NVRAM_PAYLOAD,
	    "stock RRM packet fits auxiliary scratch");
	if (!wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, slot, 100))
		return 0;
	for (unsigned i = 0; i < sizeof(wifi_stock_rrm); i++)
		payload[i] = wifi_stock_rrm[i];
	con_str("LAPIS WIFI RRM", "Submitting stock AIS RRM CID 0x5a");
	volatile uint32_t *tx = wfdma_submit_set(buffer, index, 0x5a,
	    sizeof(wifi_stock_rrm));
	int done = wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 1000) &&
	    wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX,
	    (slot + 1u) % WFDMA_TEST_COUNT, 100);
	con_hex2("LAPIS WIFI RRM", "TX=", tx[1], " DIDX=", read_status(WFDMA_TX15 + 12));
	if (done)
		replenish_wfdma_rx(2, next_event);
	return done;
}
#endif

#ifdef LAPIS_WIFI_SCAN_RF_POLICY_PROBE
static int probe_wfdma_rf_policy(unsigned *next_event)
{
	_Static_assert(WFDMA_POWER_PAYLOAD <= WFDMA_NVRAM_PAYLOAD,
	    "power-limit packet must fit in the NVRAM scratch buffer");
	uint32_t buffer = wfdma_aux_buffer();
	volatile uint8_t *payload = (volatile uint8_t *)(uintptr_t)(buffer + 64);

	for (unsigned i = 0; i <= WFDMA_POWER_FRAME_COUNT; i++) {
		unsigned size = sizeof(wifi_dbdc_policy);
		uint8_t command = 0x28;
		const uint8_t *data = wifi_dbdc_policy;
		if (i) {
			command = 0x49;
			size = WFDMA_POWER_PAYLOAD;
			data = wifi_power_limits + (i - 1) * size;
		}
		for (unsigned j = 0; j < size; j++)
			payload[j] = data[j];

		unsigned command_index = WFDMA_RF_POLICY_FIRST_TX + i;
		volatile uint32_t *tx = wfdma_submit_set(buffer, command_index, command, size);
		if (!wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 1000) ||
		    !wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX,
		    (command_index + 1) % WFDMA_TEST_COUNT, 100)) {
			con_hex2("LAPIS WIFI RF policy", "failed CID=", command, " TX=", tx[1]);
			return 0;
		}
		replenish_wfdma_rx(2, next_event);
	}
	con_hex2("LAPIS WIFI RF policy", "power frames=", WFDMA_POWER_FRAME_COUNT,
	    " DIDX=", read_status(WFDMA_TX15 + 12));
	return 1;
}
#endif

#ifdef LAPIS_WIFI_SCAN_STOCK_TWO_FEATURES_PROBE
#include "wifi_stock_scan_features.h"
static int probe_wfdma_stock_scan_features(unsigned *next_event)
{
	const unsigned index = WFDMA_FEATURE_TX;
	uint32_t buffer = wfdma_aux_buffer();
	volatile uint8_t *payload = (volatile uint8_t *)(uintptr_t)(buffer + 64u);
	_Static_assert(sizeof(wifi_stock_scan_features) == 284u &&
	    sizeof(wifi_stock_scan_features) <= WFDMA_NVRAM_PAYLOAD,
	    "two-item stock feature command must fit the auxiliary buffer");
	for (unsigned i = 0; i < sizeof(wifi_stock_scan_features); i++)
		payload[i] = wifi_stock_scan_features[i];
	con_str("LAPIS WIFI stock cfg", "Submitting AdapScan=0x0 DbdcMode=0x0");
	volatile uint32_t *tx = wfdma_submit_set(buffer, index, 0x70,
	    sizeof(wifi_stock_scan_features));
	int complete = wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 1000) &&
	    wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, (index + 1) % WFDMA_TEST_COUNT, 100);
	con_hex2("LAPIS WIFI stock cfg", "TX=", tx[1], " DIDX=", read_status(WFDMA_TX15 + 12));
	if (complete)
		replenish_wfdma_rx(2, next_event);
	return complete;
}
#endif

#ifdef LAPIS_WIFI_SCAN_PROBE
#ifdef LAPIS_WIFI_SCAN_FW_LOG_PROBE
#if !defined(LAPIS_WIFI_SCAN_RF_POLICY_PROBE) || !defined(LAPIS_WIFI_SCAN_POLL_RESET_PROBE)
#error "Firmware log probe requires the RF policy baseline and bounded scan wait"
#endif
/* MT6878 conninfra Wi-Fi log table (also verified in stock conninfra.ko).
 * Do not initialize or consume either firmware ring in this baseline probe. */
#define WIFI_LOG_OFFSET 0xb00000u
#define WIFI_LOG_SIZE 0x30000u
#define WIFI_LOG_BASE (CONNSYS_EMI_BASE + WIFI_LOG_OFFSET)
#define WIFI_LOG_RING_HEADER 32u
#define WIFI_LOG_MAX_WORDS 8u
_Static_assert(WIFI_LOG_OFFSET + WIFI_LOG_SIZE <= CONNSYS_EMI_SIZE,
    "Wi-Fi log area must fit in reserved CONNSYS EMI");

struct wifi_log_ring {
	uint32_t offset, size, write;
};

#ifdef LAPIS_WIFI_SCAN_FW_LOG_LIFECYCLE_PROBE
#if !defined(LAPIS_WIFI_SCAN_FW_LOG_EARLY_PROBE)
#error "Firmware log lifecycle probe requires the early logging baseline"
#endif

/* Match the stock conninfra initialization contract, without writing EMI
 * or acknowledging CCIF. Marker, AP state and IRQ count are host fields. */
static void wifi_log_lifecycle_snapshot(const char *phase)
{
	con_str("LAPIS WIFI fwlog lifecycle", phase);
	con_hex2("LAPIS WIFI fwlog lifecycle", "AP state=",
	    read_status(WIFI_LOG_BASE + 0x20u), " IRQ counter=",
	    read_status(WIFI_LOG_BASE + 0x30u));
	con_hex2("LAPIS WIFI fwlog lifecycle", "ready low=",
	    read_status(WIFI_LOG_BASE + 0x38u), " ready high=",
	    read_status(WIFI_LOG_BASE + 0x3cu));

	for (unsigned i = 0; i < 2; i++) {
		const uint32_t off = i ? 0x20080u : 0x40u;
		const uint32_t size = i ? 0x8000u : 0x20000u;
		const char *label = i ? "LAPIS WIFI fwlog MCU layout" :
		    "LAPIS WIFI fwlog primary layout";
		uint32_t have_off = read_status(WIFI_LOG_BASE + i * 8u);
		uint32_t have_size = read_status(WIFI_LOG_BASE + i * 8u + 4u);
		con_hex2(label, "offset=", have_off, " size=", have_size);
		if (have_off != off || have_size != size)
			continue;
		const uintptr_t guard = WIFI_LOG_BASE + off + WIFI_LOG_RING_HEADER + size;
		uint32_t valid = 1;
		for (unsigned k = 0; k < 4; k++) {
			if (read_status(guard + k * 8u) != 0x4f4c5746u ||
			    read_status(guard + k * 8u + 4u) != 0x444e4547u)
				valid = 0;
		}
		con_hex2(label, "guard valid=", valid, " producer=",
		    read_status(WIFI_LOG_BASE + off + 4u));
	}
}
#endif

#ifdef LAPIS_WIFI_SCAN_FW_LOG_STARTUP_BYTES_PROBE
#define WIFI_STARTUP_CAP (24u * 1024u)
#define WIFI_PRIMARY_OFFSET 0x40u
#define WIFI_PRIMARY_SIZE 0x20000u
#define WIFI_PRIMARY_MASK (WIFI_PRIMARY_SIZE - 1u)
static void wifi_startup_emit(void)
{
	/* The shim never moves read. The host validates read == pre-WM
	 * producer against the lifecycle line before accepting startup bytes. */
	__asm__ volatile("dsb sy" ::: "memory");
	if (read_status(WIFI_LOG_BASE) != WIFI_PRIMARY_OFFSET ||
	    read_status(WIFI_LOG_BASE + 4u) != WIFI_PRIMARY_SIZE)
		return;
	uint32_t read = read_status(WIFI_LOG_BASE + WIFI_PRIMARY_OFFSET);
	uint32_t write = read_status(WIFI_LOG_BASE + WIFI_PRIMARY_OFFSET + 4u);
	if (read >= WIFI_PRIMARY_SIZE || write >= WIFI_PRIMARY_SIZE)
		return;
	uint32_t delta = (write - read) & WIFI_PRIMARY_MASK;
	uint32_t count = delta < WIFI_STARTUP_CAP ? delta : WIFI_STARTUP_CAP;
	uint32_t first = (write - count) & WIFI_PRIMARY_MASK;
	const volatile uint8_t *ring = (const volatile uint8_t *)(uintptr_t)
	    (WIFI_LOG_BASE + WIFI_PRIMARY_OFFSET + WIFI_LOG_RING_HEADER);

	con_hex2("LAPIS WIFI fwlog dump", "consumer=", read, " producer=", write);
	ps_puts("LAPIS FWSTART delta=");
	ps_hex(delta, 8);
	ps_puts(" captured=");
	ps_hex(count, 8);
	ps_puts("\n");
	for (uint32_t i = 0; i < count; i++) {
		if (!(i & 31u))
			ps_puts("LAPIS FWSTART HEX ");
		ps_hex(ring[(first + i) & WIFI_PRIMARY_MASK], 2);
		if ((i & 31u) == 31u || i + 1u == count)
			ps_puts("\n");
	}
	__asm__ volatile("dsb sy" ::: "memory");
	if (read == read_status(WIFI_LOG_BASE + WIFI_PRIMARY_OFFSET) &&
	    write == read_status(WIFI_LOG_BASE + WIFI_PRIMARY_OFFSET + 4u))
		ps_puts("LAPIS FWSTART END\n");
	else
		ps_puts("LAPIS FWSTART UNSTABLE\n");
}
#endif

static void wifi_log_snapshot(struct wifi_log_ring rings[2])
{
	__asm__ volatile("dsb sy" ::: "memory");
#ifdef LAPIS_WIFI_SCAN_FW_LOG_LIFECYCLE_PROBE
	wifi_log_lifecycle_snapshot("active WM snapshot");
#endif
#ifdef LAPIS_WIFI_SCAN_FW_LOG_EARLY_PROBE
	/* EMIFWLOG is published by stock conninfra (AP), not a firmware ACK. */
	uint32_t ready = read_status(WIFI_LOG_BASE + 56u) == 0x46494d45u &&
	    read_status(WIFI_LOG_BASE + 60u) == 0x474f4c57u;
	con_hex2("LAPIS WIFI fwlog metadata", "AP ready=", ready,
	    " IRQ counter=", read_status(WIFI_LOG_BASE + 48u));
#endif
	for (unsigned i = 0; i < 2; i++) {
		const uint32_t off = i ? 0x20080u : 0x40u;
		const uint32_t size = i ? 0x8000u : 0x20000u;
		uint32_t advertised_off = read_status(WIFI_LOG_BASE + i * 8u);
		uint32_t advertised_size = read_status(WIFI_LOG_BASE + i * 8u + 4u);
		const char *label = i ? "LAPIS WIFI fwlog MCU" : "LAPIS WIFI fwlog primary";
		rings[i].size = 0;
		con_hex2(label, "offset=", advertised_off, " size=", advertised_size);
		if (advertised_off != off || advertised_size != size)
			continue;
		uint32_t rd = read_status(WIFI_LOG_BASE + off);
		uint32_t wr = read_status(WIFI_LOG_BASE + off + 4u);
		con_hex2(label, "read=", rd, " write=", wr);
		if (rd >= size || wr >= size)
			continue;
		rings[i] = (struct wifi_log_ring){ off, size, wr };
	}
}

static void wifi_log_delta(const struct wifi_log_ring before[2])
{
	struct wifi_log_ring after[2];
	wifi_log_snapshot(after);
	for (unsigned i = 0; i < 2; i++) {
		const char *label = i ? "LAPIS WIFI fwlog MCU" : "LAPIS WIFI fwlog primary";
		if (!before[i].size || !after[i].size) {
			con_str(label, "No valid ring metadata at both snapshots");
			continue;
		}
		const uint32_t mask = after[i].size - 1u;
		const uint32_t delta = (after[i].write - before[i].write) & mask;
		con_hex(label, delta);
		if (!delta)
			continue;
		const volatile uint8_t *data = (const volatile uint8_t *)(uintptr_t)
		    (WIFI_LOG_BASE + after[i].offset + WIFI_LOG_RING_HEADER);
		for (uint32_t j = 0; j < delta && j < WIFI_LOG_MAX_WORDS * 4; j += 4) {
			uint32_t word = 0;
			for (unsigned k = 0; k < 4 && j + k < delta; k++)
				word |= (uint32_t)data[(before[i].write + j + k) & mask] << (8 * k);
			con_hex2(label, "new byte offset=", j, " data LE=", word);
		}
	}
}
#endif
#ifdef LAPIS_WIFI_SCAN_RX_ACK_PROBE
#if !defined(LAPIS_WIFI_SCAN_RX_STATE_PROBE)
#error "Scan ACK probe requires the RX state snapshots"
#endif
/* Stock soc7_0ReadIntStatus acknowledges these exact observed bits.
 * Isolate retirement of already-latched RX2 and command-TX completion:
 * no other interrupt bits or enable masks are written. */
static void wfdma_ack_stale_scan_irqs(void)
{
	const uintptr_t reg = WFSYS_HOST_WFDMA + 0x200u;
	const uint32_t done_mask = (1u << 2) | (1u << 27);
	uint32_t before = read_status(reg);
	if (!wlan_status_valid(before)) {
		con_str("LAPIS WIFI scan ACK", "skipped invalid INT_STA");
		return;
	}
	uint32_t mask = before & done_mask;
	if (mask)
		write_control(reg, mask);
	uint32_t after = read_status(reg);
	con_hex2("LAPIS WIFI scan ACK", "before=", before, " W1C=", mask);
	con_hex("LAPIS WIFI scan ACK after", after);
}
#endif

#ifdef LAPIS_WIFI_SCAN_RX_STATE_PROBE
static void wfdma_scan_rx_state(const char *phase, const unsigned next_rx[4])
{
	const uintptr_t irq = WFSYS_HOST_WFDMA + 0x200u;
	con_str("LAPIS WIFI RX state", phase);
	con_hex2("LAPIS WIFI RX state", "INT_STA=", read_status(irq),
	    " INT_ENA=", read_status(irq + 4u));
	for (unsigned ring = 0; ring < 4; ring++) {
		const uintptr_t reg = WFDMA_RX0 + ring * 16u;
		const unsigned index = next_rx[ring] % WFDMA_TEST_COUNT;
		const uintptr_t desc = WFDMA_TEST_RX +
		    (ring * WFDMA_TEST_COUNT + index) * 16u;
		con_hex2("LAPIS WIFI RX state", "ring=", ring, " next=", index);
		con_hex2("LAPIS WIFI RX indices", "CIDX=", read_status(reg + 8u),
		    " DIDX=", read_status(reg + 12u));
		con_hex2("LAPIS WIFI RX descriptor", "word1=", read_status(desc + 4u),
		    " processed=", wfdma_scan_rx_count[ring]);
	}
}
#endif

#ifdef LAPIS_WIFI_STOCK_BSS0_NOTIFY_PROBE
/* Stock CID 0x58 is 68 bytes. The pinned wrapper zeroes the packet
 * and sets BSS, suspend, DTIM and WoW; all except suspend are zero here. */
static int probe_wfdma_bss0_notify(unsigned index, unsigned suspend, unsigned *next_event,
    uint64_t scan_start, uint64_t timer_hz)
{
	const unsigned slot = index % WFDMA_TEST_COUNT;
	const unsigned didx = (slot + 1u) % WFDMA_TEST_COUNT;
	const unsigned payload = 68u;
	_Static_assert(WFDMA_NVRAM_PAYLOAD >= 68u, "notification fits the retired auxiliary buffer");
	if (!wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, slot, 100))
		return 0;

	uint32_t buffer = wfdma_aux_buffer();
	volatile uint8_t *cmd = (volatile uint8_t *)(uintptr_t)buffer;
	for (unsigned i = 0; i < 64u + payload; i++)
		cmd[i] = 0;
	cmd[65] = suspend ? 1u : 0u;
	unsigned elapsed_ms = timer_hz ? (unsigned)((ticks() - scan_start) * 1000u / timer_hz) : 0;
	volatile uint32_t *tx = wfdma_submit_set(buffer, index, 0x58, payload);
#ifdef LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL
	const unsigned seq = index + 1u + (!suspend && index == WFDMA_SCAN_TX);
	con_hex2("LAPIS WIFI stock BSS0 notify", "suspended=", suspend, " sequence=", seq);
#else
	con_hex2("LAPIS WIFI stock BSS0 notify", "suspended=", suspend, " sequence=", index + 1u);
#endif
	if (!suspend)
		con_hex("LAPIS WIFI stock BSS0 notify resume elapsed ms", elapsed_ms);
	if (!wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 100) ||
	    !wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, didx, 100))
		return 0;
	con_hex2("LAPIS WIFI stock BSS0 notify", "TX=", tx[1], " DIDX=", read_status(WFDMA_TX15 + 12));
	replenish_wfdma_rx(2, next_event);
	return 1;
}
#endif

static uint32_t wfdma_scan_request(uint32_t buffer, unsigned command_index, uint8_t command,
    uint32_t payload_size, unsigned next_rx[4], uint64_t frequency)
{
#ifdef LAPIS_WIFI_SCAN_RX_STATE_PROBE
	if (command == 3)
		wfdma_scan_rx_state("before scan TX", next_rx);
#endif
#ifdef LAPIS_WIFI_SCAN_RX_ACK_PROBE
	if (command == 3)
		wfdma_ack_stale_scan_irqs();
#endif
#ifdef LAPIS_WIFI_SLEEPY_SCAN_DIAG
	unsigned sample = 1;
	const uint64_t interval = frequency / 10u; /* caller supplies a ten-second wait */
	if (command == 3) {
		wfdma_sleepy_owner_snapshot("before CID 0x03", 0);
#ifdef LAPIS_WIFI_SCAN_CCIF_ACK_ONCE_PROBE
		wfdma_ack_ccif_log_once();
#endif
		wfdma_sleepy_phase = 1;
	}
#endif
#ifdef LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL
	volatile uint32_t *tx = command == 3 ? 0 :
	    wfdma_submit_set(buffer, command_index, command, payload_size);
	if (!tx)
		con_str("LAPIS WIFI WM liveness", "Control: no CID 0x03 descriptor submitted");
#else
	volatile uint32_t *tx = wfdma_submit_set(buffer, command_index, command, payload_size);
#endif
	uint64_t start = ticks();
#ifdef LAPIS_WIFI_WM_LIVENESS_PROBE
	unsigned pc_count = 0, pc_valid = 0, pc_changes = 0;
	uint32_t pc_previous = 0;
	uint64_t pc_next = 0;
	uint64_t pc_interval = frequency / 500u; /* 20 ms in a ten-second window */
	if (!pc_interval)
		pc_interval = 1;
#endif
#ifdef LAPIS_WIFI_STOCK_BSS0_NOTIFY_PROBE
	int resume_complete = command != 3;
	const uint64_t timer_hz = frequency / 10u; /* full scan call supplies ten seconds */
	const uint64_t resume_after = timer_hz * 29u / 1000u;
#endif
#ifdef LAPIS_WIFI_SLEEPY_SCAN_DIAG
	if (command == 3)
		wfdma_sleepy_owner_snapshot("after CID 0x03 doorbell", 0);
#endif
	uint32_t status;
	do {
		for (unsigned ring = 0; ring < 4; ring++)
			wfdma_scan_rx_count[ring] += replenish_wfdma_rx(ring, &next_rx[ring]);
#ifdef LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL
		status = tx ? tx[1] : 0;
#else
		status = tx[1];
#endif
#ifdef LAPIS_WIFI_WM_LIVENESS_PROBE
		const uint64_t elapsed = ticks() - start;
		if (command == 3 && pc_count < 500u && elapsed >= pc_next) {
			uint32_t pc = read_status(WFSYS_PC_LOG);
			pc_count++;
			if (pc && wlan_status_valid(pc)) {
				if (pc_previous && pc_previous != pc)
					pc_changes++;
				pc_previous = pc;
				pc_valid++;
			} else {
				pc_previous = 0;
			}
			pc_next = elapsed + pc_interval;
		}
#endif
#ifdef LAPIS_WIFI_STOCK_BSS0_NOTIFY_PROBE
		if (!resume_complete && ticks() - start >= resume_after) {
#ifdef LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL
			const unsigned resume_index = command_index + (tx != 0);
			if (tx && !(status & WFDMA_DESC_DONE) &&
#else
			if (!(status & WFDMA_DESC_DONE) &&
#endif
			    !wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 100)) {
				con_str("LAPIS WIFI stock BSS0 notify", "Scan TX did not retire before resume");
				dual_reboot();
				return 0;
			}
#ifdef LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL
			if (!probe_wfdma_bss0_notify(resume_index, 0, &next_rx[2], start, timer_hz)) {
#else
			if (!probe_wfdma_bss0_notify(command_index + 1u, 0, &next_rx[2], start, timer_hz)) {
#endif
				con_str("LAPIS WIFI stock BSS0 notify", "Resume TX incomplete; returning to Android");
				dual_reboot();
				return 0;
			}
			resume_complete = 1;
		}
		if (resume_complete)
#endif
#ifdef LAPIS_WIFI_WM_LIVENESS_PROBE
		if ((status & WFDMA_DESC_DONE) && command != 3)
#else
		if ((status & WFDMA_DESC_DONE) && (command != 3 || wfdma_scan_event_seen))
#endif
			break;
#ifdef LAPIS_WIFI_SLEEPY_SCAN_DIAG
		if (command == 3 && sample < 10u && ticks() - start >= interval * sample) {
			wfdma_sleepy_owner_snapshot("during scan wait", sample);
			sample++;
		}
#endif
	} while (ticks() - start < frequency);
#ifdef LAPIS_WIFI_WM_LIVENESS_PROBE
	if (command == 3) {
		con_hex2("LAPIS WIFI WM liveness", "pc samples=", pc_count, " nonzero valid=", pc_valid);
		con_hex2("LAPIS WIFI WM liveness", "pc changes=", pc_changes,
		    " RX2 drained=", wfdma_scan_rx_count[2]);
	}
#endif
#ifdef LAPIS_WIFI_SLEEPY_SCAN_DIAG
	if (command == 3) {
		wfdma_sleepy_phase = 2;
		wfdma_sleepy_owner_snapshot("after scan wait", interval ?
		    (unsigned)((ticks() - start) / interval) : 0);
	}
#endif
#ifdef LAPIS_WIFI_SCAN_RX_STATE_PROBE
	if (command == 3)
		wfdma_scan_rx_state("after scan wait", next_rx);
#endif
	return status;
}

#ifdef LAPIS_WIFI_SCAN_FW_LOG_ENABLE_PROBE
static int probe_wfdma_enable_fwlog(unsigned *next_event)
{
	/* Stock 12-byte CMD_HEADER prefix, then four 68-byte V1 slots.
	 * The capture and stock module use one string item, CID 0x70.
	 * The caller only submits after the previous descriptor is retired. */
	static const uint8_t key[] = "EnableDbgLog";
	static const unsigned payload_size = 12u + 4u * 68u;
#ifdef LAPIS_WIFI_SCAN_FW_LOG_EARLY_PROBE
	const unsigned index = WFDMA_INIT_SEQ;
#else
	const unsigned index = WFDMA_RF_POLICY_END_TX;
#endif
	uint32_t buffer = wfdma_aux_buffer();
	volatile uint8_t *payload = (volatile uint8_t *)(uintptr_t)(buffer + 64u);
	_Static_assert(12u + 4u * 68u <= WFDMA_NVRAM_PAYLOAD, "FW log command fits aux buffer");
	_Static_assert(sizeof(key) - 1u == 12u, "stock config key length");
	for (unsigned i = 0; i < payload_size; i++)
		payload[i] = 0;
	payload[4] = 1;  /* CMD_TYPE_SET (LE32); version remains zero */
	payload[8] = 1;  /* one item */
	payload[10] = 68; /* cmdBufferLen (LE16) */
	payload[12] = 3; /* ITEM_TYPE_STR */
	payload[13] = sizeof(key) - 1;
	payload[14] = 1;
	for (unsigned i = 0; i < sizeof(key) - 1; i++)
		payload[16 + i] = key[i];
	payload[48] = '1';
	con_str("LAPIS WIFI fwlog", "Submitting EnableDbgLog=1 CID 0x70");
	volatile uint32_t *tx = wfdma_submit_set(buffer, index, 0x70, payload_size);
	int complete = wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 1000) &&
	    wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, (index + 1) % WFDMA_TEST_COUNT, 100);
	con_hex2("LAPIS WIFI fwlog enable", "TX=", tx[1], " DIDX=", read_status(WFDMA_TX15 + 12));
	if (complete)
		replenish_wfdma_rx(2, next_event);
	return complete;
}
#endif

#ifdef LAPIS_WIFI_POST_SCAN_CAP_PROBE
static void probe_wfdma_post_scan_cap(unsigned next_rx[4], uint64_t frequency)
{
#ifdef LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL
	const unsigned index = WFDMA_SCAN_TX + WFDMA_BSS0_NOTIFY_SLOT;
	const unsigned slot = index % WFDMA_TEST_COUNT;
	const unsigned seq = index + 2u;
#else
	const unsigned index = WFDMA_SCAN_TX + 1u + WFDMA_BSS0_NOTIFY_SLOT;
	const unsigned slot = index % WFDMA_TEST_COUNT;
	const unsigned seq = index + 1u;
#endif
	_Static_assert(WFDMA_SCAN_TX + 2u + WFDMA_BSS0_NOTIFY_SLOT < 256u,
	    "post-scan capability sequence fits");
	if (
#ifndef LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL
	    !(wfdma_scan_tx & WFDMA_DESC_DONE) ||
#endif
	    !wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, slot, 100)) {
		con_str("LAPIS WIFI postscan", "Skipped: scan TX did not retire");
		return;
	}

	/* Reuse the retired capability buffer, retaining the original query
	 * format. New TX slot and a new sequence prevent an old reply match. */
	volatile uint32_t *cmd = (volatile uint32_t *)(uintptr_t)WFDMA_CAP_COMMAND;
	cmd[9] = (seq << 24) | 0xa08au;
	volatile uint32_t *tx = (volatile uint32_t *)(uintptr_t)
	    (WFDMA_TEST_TX + slot * 16u);
	wfdma_cap_expected_seq = seq;
	wfdma_cap_matched = 0;
	wfdma_cap_event_id = 0;
	wfdma_cap_event_length = 0;
	wfdma_cap_elements = 0;
	wfdma_cap_tags = 0;
	tx[0] = WFDMA_CAP_COMMAND;
	tx[1] = WFDMA_DESC_LAST | (WFDMA_CAP_PACKET << 16);
	con_hex2("LAPIS WIFI postscan", "CID=", 0x8a, " sequence=", seq);
	__asm__ volatile("dsb sy" ::: "memory");
	write_control(WFDMA_TX15 + 8, (slot + 1u) % WFDMA_TEST_COUNT);
	uint64_t start = ticks();
	uint32_t status;
	do {
		for (unsigned ring = 0; ring < 4; ring++)
			wfdma_scan_rx_count[ring] += replenish_wfdma_rx(ring, &next_rx[ring]);
		status = tx[1];
		if ((status & WFDMA_DESC_DONE) && wfdma_cap_matched)
			break;
	} while (ticks() - start < frequency * 3u);
	con_hex2("LAPIS WIFI postscan", "TX=", status,
	    " DIDX=", read_status(WFDMA_TX15 + 12));
	con_hex2("LAPIS WIFI postscan", "matched=", wfdma_cap_matched,
	    " elements=", wfdma_cap_elements);
	con_hex2("LAPIS WIFI postscan", "event=", wfdma_cap_event_id,
	    " len=", wfdma_cap_event_length);
	con_hex2("LAPIS WIFI postscan", "late SCAN_DONE seen=", wfdma_scan_event_seen,
	    " scan result=", wfdma_scan_event);
}
#endif

#ifdef LAPIS_WIFI_CAP_CHECKPOINT_PROBE
static void wfdma_cap_checkpoint(const char *phase, unsigned index,
    unsigned *next_event, uint64_t frequency)
{
	const unsigned slot = index % WFDMA_TEST_COUNT;
	const unsigned didx = (slot + 1u) % WFDMA_TEST_COUNT;
#ifdef LAPIS_WIFI_IDLE_CAP_CONTROL
	/* The idle control omits the scan descriptor but keeps the final
	 * query's on-wire sequence identical to the scan experiment. */
	const unsigned seq = index + 1u + (index == WFDMA_SCAN_TX);
#else
	const unsigned seq = index + 1u;
#endif
	con_str("LAPIS WIFI checkpoint", phase);
	if (!wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, slot, 100)) {
		con_str("LAPIS WIFI checkpoint", "Previous TX did not retire; returning to Android");
		dual_reboot();
		return;
	}
	volatile uint32_t *cmd = (volatile uint32_t *)(uintptr_t)WFDMA_CAP_COMMAND;
	volatile uint32_t *tx = (volatile uint32_t *)(uintptr_t)
	    (WFDMA_TEST_TX + slot * 16u);
	wfdma_cap_expected_seq = seq;
	wfdma_cap_matched = 0;
	wfdma_cap_event_id = 0;
	wfdma_cap_event_length = 0;
	wfdma_cap_elements = 0;
	wfdma_cap_tags = 0;
	cmd[9] = (seq << 24) | 0xa08au;
	tx[0] = WFDMA_CAP_COMMAND;
	tx[1] = WFDMA_DESC_LAST | (WFDMA_CAP_PACKET << 16);
	__asm__ volatile("dsb sy" ::: "memory");
	write_control(WFDMA_TX15 + 8, didx);
	uint64_t start = ticks();
	uint32_t status;
	do {
		replenish_wfdma_rx(2, next_event);
		status = tx[1];
		if ((status & WFDMA_DESC_DONE) && wfdma_cap_matched &&
		    read_status(WFDMA_TX15 + 12) == didx)
			break;
	} while (ticks() - start < frequency * 3u);
	con_hex2("LAPIS WIFI checkpoint", "seq=", seq, " TX=", status);
	con_hex2("LAPIS WIFI checkpoint", "matched=", wfdma_cap_matched,
	    " elements=", wfdma_cap_elements);
	con_hex2("LAPIS WIFI checkpoint", "event=", wfdma_cap_event_id,
	    " len=", wfdma_cap_event_length);
	if (!(status & WFDMA_DESC_DONE) || !wfdma_cap_matched ||
	    read_status(WFDMA_TX15 + 12) != didx) {
		con_str("LAPIS WIFI checkpoint", "First failed control; returning to Android");
		dual_reboot();
	}
}
#endif

#ifdef LAPIS_WIFI_STOCK_BSS4_PROBE
static int probe_wfdma_bss4(const uint8_t *ais_mac, unsigned *next_event)
{
	uint8_t local_mac[6] = { 0x02, 0x4c, 0x41, 0x50, 0x49, 0x54 };
	int same = 1;
	for (unsigned i = 0; i < sizeof(local_mac); i++)
		if (local_mac[i] != ais_mac[i])
			same = 0;
	if (same)
		local_mac[5] ^= 1u;

	const unsigned first = WFDMA_BSS4_FIRST_TX;
	uint32_t buffer = wfdma_aux_buffer();
	volatile uint8_t *data = (volatile uint8_t *)(uintptr_t)(buffer + 64u);
	_Static_assert(WFDMA_BSS_PAYLOAD == 12u && WFDMA_BSS4_COMMANDS == 4u,
	    "replay two measured temporary BSS 4 on/off pairs");
	for (unsigned j = 0; j < WFDMA_BSS4_COMMANDS; j++) {
		const unsigned index = first + j;
		const unsigned slot = index % WFDMA_TEST_COUNT;
		const unsigned active = !(j & 1u);
		if (!wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, slot, 100))
			return 0;
		for (unsigned i = 0; i < WFDMA_BSS_PAYLOAD; i++)
			data[i] = 0;
		data[0] = 4; /* BSS index */
		data[1] = active;
		data[2] = 1; /* P2P network type */
		data[3] = 4; /* own MAC index */
		if (active)
			for (unsigned i = 0; i < sizeof(local_mac); i++)
				data[4 + i] = local_mac[i];
		data[10] = 4; /* broadcast/multicast WTBL index */
		con_hex2("LAPIS WIFI stock BSS4", "active=", active, " pair=", j / 2u + 1u);
		volatile uint32_t *tx = wfdma_submit_set(buffer, index, 0x11,
		    WFDMA_BSS_PAYLOAD);
		if (!wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 1000) ||
		    !wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX,
		    (slot + 1u) % WFDMA_TEST_COUNT, 100))
			return 0;
		replenish_wfdma_rx(2, next_event);
	}
	con_str("LAPIS WIFI stock BSS4", "Both on/off pairs completed TX");
	return 1;
}
#endif

#ifdef LAPIS_WIFI_STOCK_STA_PS_PROBE
/* From the interactive stock trace: BSS 0, profile 2, two reserved zeros.
 * This is station power saving; transmit power limits remain unchanged. */
static int probe_wfdma_stock_sta_ps(unsigned *next_event)
{
	static const uint8_t profile[] = { 0, 2, 0, 0 };
	const unsigned index = WFDMA_BSS4_FIRST_TX + WFDMA_BSS4_COMMANDS;
	const unsigned slot = index % WFDMA_TEST_COUNT;
	const unsigned didx = (slot + 1u) % WFDMA_TEST_COUNT;
	_Static_assert(WFDMA_BSS4_FIRST_TX + WFDMA_BSS4_COMMANDS + 1u +
	    WFDMA_BSS0_NOTIFY_SLOT == WFDMA_BSS_ON_TX,
	    "power profile precedes optional notification and AIS");
	if (!wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, slot, 100))
		return 0;

	uint32_t buffer = wfdma_aux_buffer();
	volatile uint8_t *cmd = (volatile uint8_t *)(uintptr_t)buffer;
	for (unsigned i = 0; i < 64; i++)
		cmd[i] = 0;
	for (unsigned i = 0; i < sizeof(profile); i++)
		cmd[64 + i] = profile[i];
	con_hex2("LAPIS WIFI stock STA PS", "CID 0x05 mode=", profile[1], " sequence=", index + 1u);
	volatile uint32_t *tx = wfdma_submit_set(buffer, index, 0x05, sizeof(profile));
	if (!wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 1000) ||
	    !wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, didx, 100))
		return 0;
	con_hex2("LAPIS WIFI stock STA PS", "TX=", tx[1], " DIDX=", read_status(WFDMA_TX15 + 12));
	replenish_wfdma_rx(2, next_event);
	return 1;
}
#endif

#ifdef LAPIS_WIFI_HOST_AIS_MAC_PROBE
#if !defined(LAPIS_WIFI_SCAN_NVRAM_PROBE) || !defined(LAPIS_WIFI_CAP_MAC_CLASS_PROBE)
#error "Host AIS MAC A/B requires verified NVRAM and the diagnostic baseline"
#endif
/* Equal to the first stock AIS address on this device (verified privately).
 * Reuse the existing build-local NVRAM array; do not add a separate copy. */
#define WFDMA_HOST_AIS_MAC_OFFSET 4u
_Static_assert(sizeof(wifi_nvram_data) >= WFDMA_HOST_AIS_MAC_OFFSET + 6u,
    "Wi-Fi NVRAM must contain a six-byte host address");
#endif

#ifdef LAPIS_WIFI_STOCK_FIRST_SCAN_ADDR_PROBE
#if !defined(LAPIS_WIFI_SCAN_DIRECTED_PROBE) || !defined(LAPIS_WIFI_STOCK_CHANNEL_LIST_PROBE)
#error "Stock first-scan address experiment requires the directed stock channel-list path"
#endif
static void wfdma_set_first_scan_addr(volatile uint8_t *scan)
{
	/* Independent synthetic LAA. Do not copy a device or network address.
	 * Match the paired flag bits set by stock scnSendScanReqV2. */
	static const uint8_t scan_addr[6] = { 0x02, 0x4c, 0x41, 0x50, 0x49, 0x55 };
	_Static_assert(0x45eu + sizeof(scan_addr) <= WFDMA_SCAN_PAYLOAD,
	    "scan MAC field must fit the 1192-byte request");
	for (unsigned i = 0; i < sizeof(scan_addr); i++)
		scan[0x45eu + i] = scan_addr[i];
	scan[6] |= 0x11u;
}
#endif

static void probe_wfdma_scan(unsigned next_event, uint64_t frequency)
{
	static const uint8_t passive_mac[6] = { 0x02, 0x4c, 0x41, 0x50, 0x49, 0x53 };
	if (!wfdma_cap_matched || !(wfdma_cap_tx_status & WFDMA_DESC_DONE)) {
		con_str("LAPIS WIFI scan", "Skipped: capability exchange incomplete");
		return;
	}
	/* DDONE can become visible before the device index advances. */
#ifdef LAPIS_WIFI_STOCK_BSS4_PROBE
	const unsigned first_bss_tx = WFDMA_BSS4_FIRST_TX;
#else
	const unsigned first_bss_tx = WFDMA_BSS_ON_TX;
#endif
	if (!wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, first_bss_tx % WFDMA_TEST_COUNT, 100)) {
		con_hex("LAPIS WIFI scan TX15 DIDX did not advance", read_status(WFDMA_TX15 + 12));
		return;
	}

	uint8_t mac_present = 0;
	for (unsigned i = 0; i < sizeof(wfdma_scan_mac); i++)
		mac_present |= wfdma_scan_mac[i];
	const uint8_t *mac = wfdma_scan_mac;
	if (!mac_present || (mac[0] & 1u)) {
		mac = passive_mac;
#ifdef LAPIS_WIFI_SCAN_DIRECTED_PROBE
		con_str("LAPIS WIFI scan", "Using local address for directed scan");
#else
		con_str("LAPIS WIFI scan", "Using local address for passive scan");
#endif
	}

	const uint8_t *activation_mac = mac;
#ifdef LAPIS_WIFI_HOST_AIS_MAC_PROBE
	const uint8_t *host_mac = wifi_nvram_data + WFDMA_HOST_AIS_MAC_OFFSET;
	uint8_t host_mac_present = 0;
	for (unsigned i = 0; i < sizeof(wfdma_scan_mac); i++)
		host_mac_present |= host_mac[i];
	if (!host_mac_present || (host_mac[0] & 3u)) {
		con_str("LAPIS WIFI MAC diagnostic", "Host AIS field invalid; returning to Android");
		dual_reboot();
		return;
	}
	activation_mac = host_mac;
	con_str("LAPIS WIFI MAC diagnostic", "AIS activation source: verified host NVRAM field");
	con_str("LAPIS WIFI MAC diagnostic", wfdma_mac_class(activation_mac, sizeof(wfdma_scan_mac)));
#elif defined(LAPIS_WIFI_CAP_MAC_CLASS_PROBE)
	con_str("LAPIS WIFI MAC diagnostic",
	    mac == passive_mac ? "AIS source: fallback" : "AIS source: capability cache");
	con_str("LAPIS WIFI MAC diagnostic", wfdma_mac_class(wfdma_scan_mac, sizeof(wfdma_scan_mac)));
#endif
	unsigned next_rx[4] = { 0, 0, next_event, 0 };
#ifdef LAPIS_WIFI_STOCK_BSS4_PROBE
	if (!probe_wfdma_bss4(mac, &next_rx[2])) {
		con_str("LAPIS WIFI stock BSS4", "TX incomplete; returning to Android");
		dual_reboot();
		return;
	}
#endif
#ifdef LAPIS_WIFI_STOCK_STA_PS_PROBE
	if (!probe_wfdma_stock_sta_ps(&next_rx[2])) {
		con_str("LAPIS WIFI stock STA PS", "TX incomplete; returning to Android");
		dual_reboot();
		return;
	}
#endif
#ifdef LAPIS_WIFI_STOCK_BSS0_NOTIFY_PROBE
	if (!probe_wfdma_bss0_notify(WFDMA_BSS_ON_TX - 1u, 1, &next_rx[2], 0, 0)) {
		con_str("LAPIS WIFI stock BSS0 notify", "Suspend TX incomplete; returning to Android");
		dual_reboot();
		return;
	}
#endif
	volatile uint8_t *activate = (volatile uint8_t *)(uintptr_t)(WFDMA_BSS_ON_COMMAND + 64);
	volatile uint8_t *deactivate = (volatile uint8_t *)(uintptr_t)(WFDMA_BSS_OFF_COMMAND + 64);
	/* AIS uses BSS 0 and own MAC index 0. */
	activate[1] = 1;
	for (unsigned i = 0; i < sizeof(wfdma_scan_mac); i++) {
		activate[4 + i] = activation_mac[i];
		deactivate[4 + i] = mac[i];
	}
	activate[10] = deactivate[10] = WFDMA_SCAN_BMC_WTBL;
#ifdef LAPIS_WIFI_SCAN_BSS_PROBE
	con_clear(BLUE);
	con_str("LAPIS WIFI BSS", "Submitting BSS activation");
#endif
	wfdma_scan_bss_tx = wfdma_scan_request(WFDMA_BSS_ON_COMMAND, WFDMA_BSS_ON_TX, 0x11,
	    WFDMA_BSS_PAYLOAD, next_rx, frequency);
	if (!(wfdma_scan_bss_tx & WFDMA_DESC_DONE)) {
		con_str("LAPIS WIFI scan", "BSS activation TX incomplete");
		return;
	}
#ifndef LAPIS_WIFI_SCAN_BSS_PROBE
	con_str("LAPIS WIFI scan", "BSS activation TX complete");
#endif
#ifdef LAPIS_WIFI_CAP_CHECKPOINT_PROBE
	wfdma_cap_checkpoint("after BSS activation", WFDMA_BSS_ON_TX + 1u,
	    &next_rx[2], frequency);
#endif
#ifdef LAPIS_WIFI_IDLE_CAP_CONTROL
#if !defined(LAPIS_WIFI_CAP_CHECKPOINT_PROBE)
#error "Idle control requires the staged capability probe"
#endif
	wfdma_scan_rx_state("before 10-second no-scan wait", next_rx);
	wfdma_ack_stale_scan_irqs();
	con_str("LAPIS WIFI idle control", "Waiting 10 seconds without SCAN_REQ_V2");
	uint64_t idle_start = ticks();
	do {
		for (unsigned ring = 0; ring < 4; ring++)
			wfdma_scan_rx_count[ring] += replenish_wfdma_rx(ring, &next_rx[ring]);
	} while (ticks() - idle_start < frequency * 10u);
	wfdma_scan_rx_state("after 10-second no-scan wait", next_rx);
	wfdma_cap_checkpoint("after 10-second no-scan wait", WFDMA_SCAN_TX,
	    &next_rx[2], frequency);
	con_str("LAPIS WIFI idle control", "Matched capability reply; returning to Android");
	dual_reboot();
	return;
#endif

#ifdef LAPIS_WIFI_SCAN_BSS_PROBE
	con_str("LAPIS WIFI BSS", "Activation TX complete. Submitting deactivation");
	wfdma_scan_stop_tx = wfdma_scan_request(WFDMA_BSS_OFF_COMMAND, WFDMA_SCAN_TX, 0x11,
	    WFDMA_BSS_PAYLOAD, next_rx, frequency);
#else
	/* Stock 1192-byte SCAN_REQ_V2. Zero is passive mode with no probe requests. */
	volatile uint8_t *scan = (volatile uint8_t *)(uintptr_t)(WFDMA_SCAN_COMMAND + 64);
#ifdef LAPIS_WIFI_SCAN_DIRECTED_PROBE
	/* Match the stock directed scan fields using a synthetic SSID. */
	static const uint8_t test_ssid[] = "LapisTest";
#ifdef LAPIS_WIFI_STOCK_CHANNEL_LIST_PROBE
#include "wifi_stock_scan_channels.h"
	_Static_assert(sizeof(wifi_stock_scan_channels) / 2u <= 32u,
	    "stock list must fit the normal channel array");
#else
	static const uint8_t channels[] = { 1, 6, 11 };
#endif
	scan[0] = WFDMA_SCAN_SEQ;
	scan[2] = 1;
	scan[3] = 4; /* SCAN_REQ_SSID_SPECIFIED */
	scan[4] = 1;
	scan[6] = 2; /* DBDC scan disabled */
	scan[7] = 1;
	scan[8] = sizeof(test_ssid) - 1; /* little-endian PARAM_SSID length */
	for (unsigned i = 0; i < sizeof(test_ssid) - 1; i++)
		scan[12 + i] = test_ssid[i];
	scan[158] = 4; /* SCAN_CHANNEL_SPECIFIED */
#ifdef LAPIS_WIFI_STOCK_CHANNEL_LIST_PROBE
	scan[159] = sizeof(wifi_stock_scan_channels) / 2u;
	for (unsigned i = 0; i < sizeof(wifi_stock_scan_channels) / 2u; i++) {
		scan[160 + i * 2] = wifi_stock_scan_channels[i][0];
		scan[161 + i * 2] = wifi_stock_scan_channels[i][1];
	}
	con_hex("LAPIS WIFI scan stock channel count", scan[159]);
#else
	scan[159] = sizeof(channels);
	for (unsigned i = 0; i < sizeof(channels); i++) {
		scan[160 + i * 2] = 1; /* BAND_2G4 */
		scan[161 + i * 2] = channels[i];
	}
#endif
#elif defined(LAPIS_WIFI_SCAN_ACTIVE_PROBE)
	/*
	 * The MT6768 reference's proven field set: active scan, wildcard
	 * SSID, DBDC scan disabled, every channel. The MT6878 driver
	 * allocates the same 1192-byte PARAM_SCAN_REQ_V2 and sets the same
	 * version-1 and ENUM_SCN_NORMAL fields.
	 */
	scan[0] = WFDMA_SCAN_SEQ;
	scan[1] = 0; /* BSS 0 */
	scan[2] = 1; /* active */
	scan[3] = 1; /* SCAN_REQ_SSID_WILDCARD */
	scan[6] = 2; /* ENUM_SCN_DBDC_SCAN_DIS */
	scan[7] = 1; /* version 1 */
	scan[158] = 0; /* every channel */
#else
	scan[0] = WFDMA_SCAN_SEQ;
	scan[7] = 1;
	scan[154] = WFDMA_SCAN_DWELL;
	scan[156] = WFDMA_SCAN_TIMEOUT & 0xffu;
	scan[157] = WFDMA_SCAN_TIMEOUT >> 8;
	scan[158] = 4; /* SCAN_CHANNEL_SPECIFIED */
	scan[159] = 1;
	scan[160] = 1; /* BAND_2G4 */
	scan[161] = WFDMA_SCAN_CHANNEL;
	scan[828] = WFDMA_SCAN_DWELL;
#endif
	scan[1164] = 1; /* ENUM_SCN_NORMAL */
#ifdef LAPIS_WIFI_STOCK_FIRST_SCAN_ADDR_PROBE
	wfdma_set_first_scan_addr(scan);
	con_hex("LAPIS WIFI scan flags with synthetic local address", scan[6]);
#endif
#ifdef LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL
	con_str("LAPIS WIFI scan", "Measuring the matched window without SCAN_REQ_V2");
#elif defined(LAPIS_WIFI_BEFORE_SCAN_RESET_PROBE)
	con_str("LAPIS WIFI scan", "Preparing the CID 0x03 stop-before-submit checkpoint");
#else
	wfdma_scan_sent = 1;
	con_str("LAPIS WIFI scan", "Submitting SCAN_REQ_V2");
#endif
#if defined(LAPIS_WIFI_SCAN_POLL_RESET_PROBE)
	/*
	 * Poll the bounded scan wait, record the TX status and SCAN_DONE,
	 * then warm-reset without the DMA-stop/rollback path. The reset
	 * keeps the pstore log, so the result is recoverable from Android.
	 */
#ifdef LAPIS_WIFI_SCAN_FW_LOG_PROBE
	struct wifi_log_ring log_before[2];
	con_str("LAPIS WIFI fwlog", "before SCAN_REQ_V2");
	wifi_log_snapshot(log_before);
#endif
	wfdma_scan_tx = wfdma_scan_request(WFDMA_SCAN_COMMAND, WFDMA_SCAN_TX, 3, WFDMA_SCAN_PAYLOAD,
	    next_rx, frequency * 10);
#ifdef LAPIS_WIFI_SCAN_FW_LOG_PROBE
	con_str("LAPIS WIFI fwlog", "after scan wait");
	wifi_log_delta(log_before);
#endif
#ifdef LAPIS_WIFI_SCAN_FW_LOG_STARTUP_BYTES_PROBE
	wifi_startup_emit();
#endif
#ifndef LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL
	con_hex("LAPIS WIFI scan SCAN_REQ_V2 TX", wfdma_scan_tx);
	con_str("LAPIS WIFI scan", wfdma_scan_event_seen ?
	    "SCAN_DONE received" : "SCAN_DONE not seen");
	con_hex2("LAPIS WIFI scan", "SCAN_DONE=", wfdma_scan_event,
	    " beacons=", wfdma_scan_beacons);
#endif
#ifdef LAPIS_WIFI_POST_SCAN_CAP_PROBE
	probe_wfdma_post_scan_cap(next_rx, frequency);
#endif
#ifdef LAPIS_WIFI_SLEEPY_SCAN_DIAG
	con_hex("LAPIS WIFI sleep diag event total", wfdma_sleepy_seen);
#endif
	con_str("LAPIS WIFI scan", "warm reset to Android");
	__asm__ volatile("dsb sy" ::: "memory");
	dual_reboot();
#elif defined(LAPIS_WIFI_SCAN_RESET_PROBE)
	/*
	 * Diagnostic: queue the request and warm-reset immediately, without
	 * any MMIO read after the doorbell. If the scan wedges the bus, the
	 * reset still happens before the first read; if it does not, the
	 * pstore log survives into the Android boot.
	 */
	wfdma_submit_set(WFDMA_SCAN_COMMAND, WFDMA_SCAN_TX, 3, WFDMA_SCAN_PAYLOAD);
	con_str("LAPIS WIFI scan", "SCAN_REQ_V2 queued; warm reset to Android");
	__asm__ volatile("dsb sy" ::: "memory");
	dual_reboot();
#else
	wfdma_scan_tx = wfdma_scan_request(WFDMA_SCAN_COMMAND, WFDMA_SCAN_TX, 3, WFDMA_SCAN_PAYLOAD,
	    next_rx, frequency * 3);
	con_hex("LAPIS WIFI scan SCAN_REQ_V2 TX", wfdma_scan_tx);
	con_str("LAPIS WIFI scan", wfdma_scan_event_seen ?
	    "SCAN_DONE received" : "SCAN_DONE not seen");
	if (wfdma_scan_tx & WFDMA_DESC_DONE)
		wfdma_scan_stop_tx = wfdma_scan_request(WFDMA_BSS_OFF_COMMAND, WFDMA_BSS_OFF_TX, 0x11,
		    WFDMA_BSS_PAYLOAD, next_rx, frequency);
#endif
#endif
}

static const char *wfdma_scan_summary(void)
{
#ifdef LAPIS_WIFI_SCAN_BSS_PROBE
	if (!(wfdma_scan_bss_tx & WFDMA_DESC_DONE))
		return "BSS activation incomplete";
	return wfdma_scan_stop_tx & WFDMA_DESC_DONE ?
	    "BSS activation and deactivation TX complete" : "BSS deactivation incomplete";
#else
	if (!wfdma_scan_sent)
		return "Passive scan not submitted";
	if (!(wfdma_scan_tx & WFDMA_DESC_DONE))
		return "Scan TX incomplete";
	if (!wfdma_scan_event_seen)
		return "SCAN_DONE missing";
	return (wfdma_scan_event & 0xffffu) == 0x0701u ? "Passive scan complete" : "Scan stopped early";
#endif
}
#endif

static void probe_wfdma_capability(uint64_t frequency)
{
	if (!wfdma_has_reply || wfdma_fw_status || !(wfdma_tx_status & WFDMA_DESC_DONE))
		return;
	unsigned next_rx = 0;
	uint64_t start = ticks();
	int ready;
	do {
		wfdma_cap_rx_count += replenish_wfdma_rx(2, &next_rx);
		uint32_t status = read_status(WFSYS_READY_STATUS);
		ready = wlan_status_valid(status) && (status & WFSYS_READY_MASK) == WFSYS_READY_MASK;
	} while (!ready && ticks() - start < frequency);
	if (!ready || read_status(WFDMA_TX15 + 12) != WFDMA_INIT_SEQ)
		return;
#ifdef LAPIS_WIFI_SCAN_FW_LOG_EARLY_PROBE
	struct wifi_log_ring log_before_enable[2];
	con_str("LAPIS WIFI fwlog", "before early EnableDbgLog");
	wifi_log_snapshot(log_before_enable);
	if (!probe_wfdma_enable_fwlog(&next_rx))
		return;
#endif

	/* Normal CONNAC2X query header, separate from the completed init command. */
	volatile uint32_t *cmd = (volatile uint32_t *)(uintptr_t)WFDMA_CAP_COMMAND;
	cmd[0] = 0x01000000u | WFDMA_CAP_PACKET;
	cmd[1] = 0x00010000u;
	cmd[8] = WFDMA_CAP_PACKET - 32;
	cmd[9] = (WFDMA_CAP_SEQ << 24) | 0xa08au;
	volatile uint32_t *tx = (volatile uint32_t *)(uintptr_t)(WFDMA_TEST_TX + WFDMA_CAP_TX * 16);
	tx[0] = WFDMA_CAP_COMMAND;
	tx[1] = WFDMA_DESC_LAST | (WFDMA_CAP_PACKET << 16);
	__asm__ volatile("dsb sy" ::: "memory");
#ifdef LAPIS_WIFI_POST_SCAN_CAP_PROBE
	wfdma_cap_expected_seq = WFDMA_CAP_SEQ;
#endif
	wfdma_cap_sent = 1;
	start = ticks();
	write_control(WFDMA_TX15 + 8, WFDMA_CAP_SEQ);
	do {
		wfdma_cap_rx_count += replenish_wfdma_rx(2, &next_rx);
		wfdma_cap_tx_status = tx[1];
		if ((wfdma_cap_tx_status & WFDMA_DESC_DONE) && wfdma_cap_matched)
			break;
	} while (ticks() - start < frequency * 3);
#ifdef LAPIS_WIFI_SCAN_FW_LOG_EARLY_PROBE
	con_str("LAPIS WIFI fwlog", wfdma_cap_matched ?
	    "after early EnableDbgLog and matched capability reply" :
	    "after early EnableDbgLog; capability reply not matched");
	wifi_log_delta(log_before_enable);
#endif
#ifdef LAPIS_WIFI_BASIC_CONFIG_PROBE
#ifdef LAPIS_WIFI_CAP_CHECKPOINT_PROBE
	if (!wfdma_cap_matched || !(wfdma_cap_tx_status & WFDMA_DESC_DONE)) {
		con_str("LAPIS WIFI checkpoint", "Initial capability query failed; returning to Android");
		dual_reboot();
		return;
	}
	wfdma_cap_checkpoint("repeat before Basic Config", WFDMA_CAP_SEQ, &next_rx, frequency);
#endif
	probe_wfdma_basic_config();
#ifdef LAPIS_WIFI_SCAN_PROBE
	report_wfdma_basic_config();
	if (!(wfdma_basic_tx & WFDMA_DESC_DONE) || wfdma_basic_didx != WFDMA_BASIC_DIDX)
		return;
#ifdef LAPIS_WIFI_CAP_CHECKPOINT_PROBE
	wfdma_cap_checkpoint("after Basic Config", WFDMA_BASIC_DIDX, &next_rx, frequency);
#endif
#ifdef LAPIS_WIFI_STOCK_RRM_PROBE
	if (!probe_wfdma_rrm(&next_rx)) {
		con_str("LAPIS WIFI RRM", "TX did not complete; returning to Android");
		dual_reboot();
		return;
	}
#endif
#ifdef LAPIS_WIFI_SCAN_DOMAIN_PROBE
	if (!probe_wfdma_domain())
		return;
#ifdef LAPIS_WIFI_CAP_CHECKPOINT_PROBE
	wfdma_cap_checkpoint("after domain", WFDMA_DOMAIN_DIDX, &next_rx, frequency);
#endif
#endif
#ifdef LAPIS_WIFI_SCAN_NVRAM_PROBE
	if (!probe_wfdma_nvram(&next_rx))
		return;
#ifdef LAPIS_WIFI_CAP_CHECKPOINT_PROBE
	wfdma_cap_checkpoint("after NVRAM", WFDMA_NVRAM_END_TX, &next_rx, frequency);
#endif
#endif
#ifdef LAPIS_WIFI_SCAN_RF_POLICY_PROBE
	if (!probe_wfdma_rf_policy(&next_rx))
		return;
#ifdef LAPIS_WIFI_CAP_CHECKPOINT_PROBE
	wfdma_cap_checkpoint("after RF policy", WFDMA_RF_POLICY_END_TX, &next_rx, frequency);
#endif
#ifdef LAPIS_WIFI_SCAN_STOCK_TWO_FEATURES_PROBE
	if (!probe_wfdma_stock_scan_features(&next_rx))
		return;
#ifdef LAPIS_WIFI_CAP_CHECKPOINT_PROBE
	wfdma_cap_checkpoint("after two stock features", WFDMA_FEATURE_TX + 1u, &next_rx, frequency);
#endif
#endif
#if defined(LAPIS_WIFI_SCAN_FW_LOG_ENABLE_PROBE) && !defined(LAPIS_WIFI_SCAN_FW_LOG_EARLY_PROBE)
	struct wifi_log_ring log_before_enable[2];
	con_str("LAPIS WIFI fwlog", "before EnableDbgLog");
	wifi_log_snapshot(log_before_enable);
	if (!probe_wfdma_enable_fwlog(&next_rx))
		return;
	con_str("LAPIS WIFI fwlog", "after EnableDbgLog TX");
	wifi_log_delta(log_before_enable);
#endif
#endif
#endif
#endif
#ifdef LAPIS_WIFI_SCAN_PROBE
	probe_wfdma_scan(next_rx, frequency);
#endif
}

static const char *wfdma_cap_summary(void)
{
	if (!wfdma_cap_sent)
		return "Capability query skipped";
	if (!(wfdma_cap_tx_status & WFDMA_DESC_DONE))
		return "Capability TX incomplete";
	return wfdma_cap_matched ? "Capability reply matched" : "Capability reply not matched";
}
#endif

#ifdef LAPIS_WIFI_RX2_TRACE
#define WFDMA_RX2_TRACE_BYTES 48u
static unsigned wfdma_rx2_done;

/* Snapshot only completed init traffic after the DMA engines stop. */
static void log_wfdma_rx2(void)
{
	__asm__ volatile("dsb sy" ::: "memory");
	for (unsigned i = 0; i < WFDMA_TEST_COUNT; i++) {
		uintptr_t desc = WFDMA_TEST_RX + (2 * WFDMA_TEST_COUNT + i) * 16;
		uint32_t status = read_status(desc + 4);
		if (!(status & WFDMA_DESC_DONE))
			continue;
		wfdma_rx2_done++;
		con_hex2("LAPIS WIFI RX2", "slot=", i, " desc=", status);
		unsigned length = (status >> 16) & 0x3fffu;
		if (length > WFDMA_RX_BUFFER) {
			con_str("LAPIS WIFI RX2", "Descriptor length exceeds buffer");
			continue;
		}
		if (length > WFDMA_RX2_TRACE_BYTES)
			length = WFDMA_RX2_TRACE_BYTES;
		uintptr_t buffer = wfdma_rx_buffer(2, i);
		for (unsigned offset = 0; offset + 4 <= length; offset += 4)
			con_hex2("LAPIS WIFI RX2", "offset=", offset, " word=", read_status(buffer + offset));
	}
	con_hex("LAPIS WIFI RX2 complete", wfdma_rx2_done);
}
#endif

static const char *wfdma_dma_summary(void)
{
	if (!wfdma_setup_ok)
		return "DMA setup incomplete";
	if (!wfdma_restored)
		return "DMA restore unverified";
	if (!wfdma_sent)
		return "DMA start did not latch";
	if (!(wfdma_tx_status & WFDMA_DESC_DONE))
		return "TX15 completion missing";
	if (!wfdma_has_reply)
		return "TX done; reply missing";
	return wfdma_fw_status ? "Firmware returned error" : "Firmware start reply received";
}

static void probe_wfdma_dma(void)
{
	static const uint8_t unused_tx_rings[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 14, 16, 17, 18 };
	uint32_t cfg = read_status(WFDMA_GLO_CFG);
	uint32_t tx_count = read_status(WFDMA_TX15 + 4);
	uint32_t tx_prefetch = read_status(WFDMA_TX15_PREFETCH);
	uint32_t rx_count[WFDMA_RX_RINGS], rx_prefetch[WFDMA_RX_RINGS];
	uint64_t sctlr;
	__asm__ volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
	if (sctlr & 5u) {
		con_str("LAPIS WIFI WFDMA", "DMA skipped: EL1 MMU or data cache is enabled");
		return;
	}
	if (!wlan_dma_pool_matches(wlan_handoff_fdt)) {
		con_str("LAPIS WIFI WFDMA", "DMA skipped: WLAN reservation differs at handoff");
		return;
	}
	if (!wlan_status_valid(cfg) || (cfg & WFDMA_ACTIVE) || tx_count != 0x200 ||
	    !wlan_status_valid(tx_prefetch) || !wfdma_ring_matches(WFDMA_TX15, 0, tx_count, 0)) {
		con_str("LAPIS WIFI WFDMA", "DMA skipped: TX15 or GLO_CFG baseline differs");
		return;
	}
	for (unsigned i = 0; i < sizeof(unused_tx_rings); i++) {
		uintptr_t ring = WFDMA_TX0 + unused_tx_rings[i] * 16;
		if (read_status(ring) || read_status(ring + 8) || read_status(ring + 12)) {
			con_hex("LAPIS WIFI WFDMA unexpected TX ring state", unused_tx_rings[i]);
			return;
		}
	}
	for (unsigned i = 0; i < WFDMA_RX_RINGS; i++) {
		uintptr_t ring = WFDMA_RX0 + i * 16;
		rx_count[i] = read_status(ring + 4);
		rx_prefetch[i] = read_status(WFDMA_RX0_PREFETCH + i * 4);
		if (rx_count[i] > 0x200 || !wlan_status_valid(rx_prefetch[i]) ||
		    !wfdma_ring_matches(ring, 0, rx_count[i], 0)) {
			con_hex2("LAPIS WIFI WFDMA", "RX baseline differs ring=", i, " count=", rx_count[i]);
			return;
		}
	}

	con_hex2("LAPIS WIFI WFDMA", "scratch=", WFDMA_TEST_BASE, " bytes=", WFDMA_MEMORY_SIZE);
	prepare_wfdma_memory();
	set_wfdma_ring(WFDMA_TX15, WFDMA_TEST_TX, WFDMA_TEST_COUNT, 0);
	write_control(WFDMA_TX15_PREFETCH, 0x02c00004u);
	wfdma_setup_ok = read_status(WFDMA_TX15_PREFETCH) == 0x02c00004u &&
	    wfdma_ring_matches(WFDMA_TX15, WFDMA_TEST_TX, WFDMA_TEST_COUNT, 0);
	for (unsigned i = 0; i < WFDMA_RX_RINGS; i++) {
		uintptr_t ring = WFDMA_RX0 + i * 16;
		uint32_t base = WFDMA_TEST_RX + i * WFDMA_TEST_COUNT * 16;
		uint32_t prefetch = 4 + i * 0x00400000u;
		set_wfdma_ring(ring, base, WFDMA_TEST_COUNT, WFDMA_TEST_COUNT - 1);
		write_control(WFDMA_RX0_PREFETCH + i * 4, prefetch);
		wfdma_setup_ok &= wfdma_ring_matches(ring, base, WFDMA_TEST_COUNT, WFDMA_TEST_COUNT - 1) &&
		    read_status(WFDMA_RX0_PREFETCH + i * 4) == prefetch;
	}

	wfdma_setup_ok &= read_status(WFDMA_GLO_CFG) == cfg;
	if (wfdma_setup_ok) {
		/* Installed AXI config with manual-prefetch mode and the 36-bit address bit. */
		uint32_t enabled_cfg = (cfg | 0x54201475u) & ~WFDMA_PREFETCH_CHAIN;
		write_control(WFDMA_GLO_CFG, enabled_cfg);
		uint32_t actual = read_status(WFDMA_GLO_CFG);
		con_hex2("LAPIS WIFI WFDMA", "enable requested=", enabled_cfg, " actual=", actual);
		if (wlan_status_valid(actual) && ((actual ^ enabled_cfg) & ~WFDMA_DMA_BUSY) == 0) {
			uint64_t frequency;
			__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frequency));
#ifdef LAPIS_WIFI_PHY_CAL_PROBE
			if (!probe_wfdma_phy_cal(frequency)) {
				con_str("LAPIS WIFI PHY", "Calibration incomplete; warm reset to Android");
				dual_reboot();
			}
#endif
			uint64_t start = ticks();
			wfdma_sent = 1;
			write_control(WFDMA_TX15 + 8, WFDMA_INIT_SEQ);
			do {
				wfdma_tx_status = read_status(WFDMA_TEST_TX + (WFDMA_INIT_SEQ - 1) * 16 + 4);
				if (!wfdma_has_reply)
					wfdma_has_reply = read_wfdma_reply();
				if ((wfdma_tx_status & WFDMA_DESC_DONE) && wfdma_has_reply)
					break;
			} while (ticks() - start < frequency);
#ifdef LAPIS_WIFI_CAPABILITY_PROBE
			probe_wfdma_capability(frequency);
#endif
		}
		write_control(WFDMA_GLO_CFG, cfg);
		if (!wait_status(WFDMA_GLO_CFG, WFDMA_ACTIVE, 0)) {
			con_str("LAPIS WIFI WFDMA", "DMA did not stop; resetting phone");
			dual_reboot();
		}
	}
	con_hex2("LAPIS WIFI WFDMA", "TX desc=", wfdma_tx_status, " RX desc=", wfdma_rx_status);
	con_hex2("LAPIS WIFI WFDMA", "TX didx=", read_status(WFDMA_TX15 + 12),
	    " RX2 didx=", read_status(WFDMA_RX2 + 12));
	if (wfdma_has_reply)
		con_hex("LAPIS WIFI WFDMA firmware status", wfdma_fw_status);
#ifdef LAPIS_WIFI_CAPABILITY_PROBE
	con_str("LAPIS WIFI WFDMA", wfdma_cap_summary());
	con_hex2("LAPIS WIFI capability", "TX desc=", wfdma_cap_tx_status, " RX entries=", wfdma_cap_rx_count);
	con_hex2("LAPIS WIFI capability", "event word=", wfdma_cap_event_id, " length=", wfdma_cap_event_length);
	con_hex2("LAPIS WIFI capability", "elements=", wfdma_cap_elements, " tags=", wfdma_cap_tags);
#endif
#ifdef LAPIS_WIFI_BASIC_CONFIG_PROBE
	report_wfdma_basic_config();
#endif
#ifdef LAPIS_WIFI_SCAN_PROBE
	con_str("LAPIS WIFI WFDMA", wfdma_scan_summary());
	con_hex2("LAPIS WIFI scan", "BSS TX=", wfdma_scan_bss_tx, " scan TX=", wfdma_scan_tx);
	con_hex2("LAPIS WIFI scan", "SCAN_DONE=", wfdma_scan_event, " beacons=", wfdma_scan_beacons);
	con_hex2("LAPIS WIFI scan", "RX0=", wfdma_scan_rx_count[0], " RX2=", wfdma_scan_rx_count[2]);
	con_hex("LAPIS WIFI scan BSS stop TX", wfdma_scan_stop_tx);
#endif
#ifdef LAPIS_WIFI_RX2_TRACE
	if (wfdma_sent)
		log_wfdma_rx2();
#endif

	if (wfdma_setup_ok) {
		write_control(WFDMA_RST_DTX, 1u << 15);
		write_control(WFDMA_RST_DRX, (1u << WFDMA_RX_RINGS) - 1);
	}
	set_wfdma_ring(WFDMA_TX15, 0, tx_count, 0);
	write_control(WFDMA_TX15_PREFETCH, tx_prefetch);
	wfdma_restored = wfdma_ring_matches(WFDMA_TX15, 0, tx_count, 0) &&
	    read_status(WFDMA_TX15_PREFETCH) == tx_prefetch && read_status(WFDMA_GLO_CFG) == cfg;
	for (unsigned i = 0; i < WFDMA_RX_RINGS; i++) {
		uintptr_t ring = WFDMA_RX0 + i * 16;
		set_wfdma_ring(ring, 0, rx_count[i], 0);
		write_control(WFDMA_RX0_PREFETCH + i * 4, rx_prefetch[i]);
		wfdma_restored &= wfdma_ring_matches(ring, 0, rx_count[i], 0) &&
		    read_status(WFDMA_RX0_PREFETCH + i * 4) == rx_prefetch[i];
	}
	volatile uint32_t *memory = (volatile uint32_t *)(uintptr_t)WFDMA_TEST_BASE;
	for (unsigned i = 0; i < WFDMA_MEMORY_SIZE / 4; i++)
		memory[i] = wfdma_saved_memory[i];
	__asm__ volatile("dsb sy" ::: "memory");
	for (unsigned i = 0; i < WFDMA_MEMORY_SIZE / 4; i++) {
		if (memory[i] != wfdma_saved_memory[i]) {
			wfdma_restored = 0;
			break;
		}
	}
	con_str("LAPIS WIFI WFDMA", wfdma_restored ? "Original DMA state verified" : "Original DMA state unverified");
	con_str("LAPIS WIFI WFDMA", wfdma_dma_summary());
}
#endif

static void probe_wlan_host(void)
{
	wlan_owner_checked = 1;
	wlan_owner_before = read_status(WFSYS_BAND0_LPCTL);
	wlan_owner_host = wlan_owner_after = wlan_owner_before;
	if (!wlan_status_valid(wlan_owner_before)) {
		con_hex("LAPIS WIFI host ownership register unreadable", wlan_owner_before);
		return;
	}

	int requested = (wlan_owner_before & WFSYS_FW_OWN_STATE) != 0;
	if (requested) {
		write_control(WFSYS_BAND0_LPCTL, WFSYS_FW_OWN_CLEAR);
		wlan_owner_host = read_wlan_owner(0);
	}
	con_hex2("LAPIS WIFI host ownership", "before=", wlan_owner_before,
	    " active=", wlan_owner_host);
	if (wlan_status_valid(wlan_owner_host) && !(wlan_owner_host & WFSYS_FW_OWN_STATE)) {
		con_str("LAPIS WIFI", requested ? "Host ownership acquired" : "Host already owns WLAN");
		con_hex("LAPIS WIFI WFDMA GLO_CFG", read_status(WFSYS_HOST_WFDMA + 0x208));
		log_wfdma_ring("LAPIS WIFI WFDMA TX15", WFSYS_HOST_WFDMA + 0x3f0);
		log_wfdma_ring("LAPIS WIFI WFDMA TX16", WFSYS_HOST_WFDMA + 0x400);
		log_wfdma_ring("LAPIS WIFI WFDMA RX0", WFSYS_HOST_WFDMA + 0x500);
		log_wfdma_ring("LAPIS WIFI WFDMA RX1", WFSYS_HOST_WFDMA + 0x510);
		log_wfdma_ring("LAPIS WIFI WFDMA RX2", WFSYS_HOST_WFDMA + 0x520);
		log_wfdma_ring("LAPIS WIFI WFDMA RX3", WFSYS_HOST_WFDMA + 0x530);
#ifdef LAPIS_WIFI_DMA_PROBE
		probe_wfdma_dma();
		poll_wlan_ready();
#elif defined(LAPIS_WIFI_RING_PROBE)
		probe_wfdma_rings();
		if (wfdma_ring_result != WFDMA_RINGS_RESTORE_FAILED)
			poll_wlan_ready();
#else
		poll_wlan_ready();
#endif
	} else {
		con_str("LAPIS WIFI", "Host ownership not observed");
	}

	wlan_owner_after = read_status(WFSYS_BAND0_LPCTL);
	if (requested && wlan_status_valid(wlan_owner_after) &&
	    !(wlan_owner_after & WFSYS_FW_OWN_STATE)) {
		write_control(WFSYS_BAND0_LPCTL, WFSYS_FW_OWN_SET);
		wlan_owner_after = read_wlan_owner(WFSYS_FW_OWN_STATE);
	}
	con_hex("LAPIS WIFI host ownership after", wlan_owner_after);
	if (!wlan_status_valid(wlan_owner_after) ||
	    ((wlan_owner_before ^ wlan_owner_after) & WFSYS_FW_OWN_STATE))
		con_str("LAPIS WIFI", "Ownership restore unverified; proceeding to full reboot");
}
#endif
#endif

static void run_wfsys_rom(void)
{
	uint32_t reset = read_status(WFSYS_CPU_RESET);
	log_rom_state("LAPIS WIFI WM before");
	if (reset & 1u) {
		con_str("LAPIS WIFI", "ROM test skipped: WM reset already released");
		return;
	}

#ifdef LAPIS_WIFI_SCAN_FW_LOG_LIFECYCLE_PROBE
	wifi_log_lifecycle_snapshot("before WM release");
#endif
	con_str("LAPIS WIFI", "releasing WM CPU for ROM test");
#ifdef LAPIS_WIFI_READY_PROBE
	wlan_ready_before = read_status(WFSYS_READY_STATUS);
#endif
#ifdef LAPIS_WIFI_WM_TIMELINE_PROBE
#ifdef LAPIS_WIFI_EMI_ACK_PROBE
	struct emi_ack_sample before_emi = sample_emi_ack();
	print_emi_ack("LAPIS WIFI EMI ack before WM", &before_emi);
#endif
#ifdef LAPIS_WIFI_EMI_ROUTE_PROBE
	struct emi_route_sample before_route = sample_emi_route();
	print_emi_route("LAPIS WIFI EMI route before WM", &before_route);
#endif
	uint32_t initial_bus = read_status(0x1804b040UL);
	uint64_t start = ticks();
#endif
	write_control(WFSYS_CPU_RESET, reset | 1u);
	int released = read_status(WFSYS_CPU_RESET) & 1u;
#ifndef LAPIS_WIFI_WM_TIMELINE_PROBE
	con_hex("LAPIS WIFI WM_RESET_N readback", released);
#endif
	if (released) {
#ifdef LAPIS_WIFI_WM_TIMELINE_PROBE
		int idle = trace_wm_startup(start, initial_bus);
		con_hex("LAPIS WIFI WM_RESET_N readback", released);
#else
		int idle = wait_status_ms(WFSYS_MON_OUTPUT, UINT32_MAX, WFSYS_ROM_IDLE, 10);
		log_rom_state("LAPIS WIFI WM early");
		if (!idle) {
			idle = wait_status_ms(WFSYS_MON_OUTPUT, UINT32_MAX, WFSYS_ROM_IDLE, 190);
			log_rom_state("LAPIS WIFI WM 200ms");
		}
		if (!idle)
			idle = wait_status_ms(WFSYS_MON_OUTPUT, UINT32_MAX, WFSYS_ROM_IDLE, 800);
		if (!idle)
			idle = read_status(WFSYS_ROM_INDEX) == WFSYS_ROM_IDLE;
#endif
		log_rom_state("LAPIS WIFI WM final");
#if defined(LAPIS_WIFI_DDR_TIMEOUT_PROBE) || defined(LAPIS_WIFI_ATF_REMAP_PROBE)
		wm_rom_result = idle ? 1 : -1;
#endif
#ifdef LAPIS_WIFI_DDR_TIMEOUT_PROBE
		ddr_final_pc = read_status(WFSYS_PC_LOG);
#endif
		con_str("LAPIS WIFI", idle ? "WM ROM reached idle" : "WM ROM idle timed out");
#ifdef LAPIS_WIFI_READY_PROBE
		if (idle)
#ifdef LAPIS_WIFI_HOST_OWN_PROBE
			probe_wlan_host();
#else
			poll_wlan_ready();
#endif
#endif
#ifdef LAPIS_WIFI_VENDOR_STARTUP_PROBE
		if (!idle)
			log_wfsys_stall();
#endif
	} else {
		con_str("LAPIS WIFI", "WM reset release did not latch");
	}
	write_control(WFSYS_CPU_RESET, reset);
}

static void try_wfsys_monitor(void)
{
	uint32_t enable = read_status(WFSYS_MON_ENABLE);
	uint32_t select = read_status(WFSYS_MON_SELECT);
	write_control(WFSYS_MON_ENABLE, enable | 1u);
	write_control(WFSYS_MON_SELECT, (select & ~31u) | 12u);
	uint32_t before = read_status(WFSYS_MON_OUTPUT);
	con_hex("LAPIS WIFI WF_MON_BEFORE", before);
	if (!(read_status(WFSYS_MON_ENABLE) & 1u) ||
	    (read_status(WFSYS_MON_SELECT) & 31u) != 12u) {
		con_str("LAPIS WIFI", "ROM test skipped: monitor configuration did not latch");
	} else if (before == WFSYS_ROM_IDLE || read_status(WFSYS_ROM_INDEX) == WFSYS_ROM_IDLE) {
		con_str("LAPIS WIFI", "ROM test skipped: idle marker already present");
	} else {
		run_wfsys_rom();
	}
	write_control(WFSYS_MON_SELECT, select);
	write_control(WFSYS_MON_ENABLE, enable);
	if (read_status(WFSYS_MON_SELECT) != select || read_status(WFSYS_MON_ENABLE) != enable ||
	    (read_status(WFSYS_CPU_RESET) & 1u)) {
		con_str("LAPIS WIFI", "ROM control restore could not be verified");
		dual_power_reboot();
	}
}

#ifdef LAPIS_WIFI_VENDOR_STARTUP_PROBE
#define WFSYS_BUS_TIMEOUT	0x184f0440UL
#define WFSYS_BUS_TIMEOUT_MASK	0x900000ffu
#define WFSYS_BUS_TIMEOUT_VALUE	0x90000003u
#define WFSYS_DEBUG_TARGET	0x810f0000u
#define WFSYS_DEBUG_BUSY	0x1850000cUL
#define WFSYS_DEBUG_CLOCK	(1u << 3)
#define WFSYS_DEBUG_CLEAR	(1u << 9)
#define WFSYS_DEBUG_THRESHOLD	0x04f50000u
#define WFSYS_DEBUG_FIELDS	0xffff021cu
#define WFSYS_DEBUG_ENABLE	0x1cu
#define WFSYS_DEBUG_BUSY_MASK	(1u << 8)

/* Match the bus timeout and debug-window setup from MediaTek's
 * wf_pwr_on_consys_mcu(). Restore the window while WFSYS is still on. */
static void try_wfsys_vendor_monitor(void)
{
	uint32_t timeout = read_status(WFSYS_BUS_TIMEOUT);
	uint32_t remap = read_status(WFSYS_DEBUG_REMAP);
	uint32_t configured_timeout = (timeout & ~WFSYS_BUS_TIMEOUT_MASK) | WFSYS_BUS_TIMEOUT_VALUE;
	write_control(WFSYS_BUS_TIMEOUT, configured_timeout);
	write_control(WFSYS_DEBUG_REMAP, WFSYS_DEBUG_TARGET);
	uint32_t active_remap = read_status(WFSYS_DEBUG_REMAP);
	con_hex2("LAPIS WIFI", "WM_TIMEOUT=", read_status(WFSYS_BUS_TIMEOUT),
	    " DEBUG_REMAP=", active_remap);

	if (active_remap == WFSYS_DEBUG_TARGET) {
		uint32_t control = read_status(WFSYS_DEBUG_CONTROL);
		uint32_t busy = read_status(WFSYS_DEBUG_BUSY);
		uint32_t clock = (control | WFSYS_DEBUG_CLOCK) & ~WFSYS_DEBUG_CLEAR;
		write_control(WFSYS_DEBUG_CONTROL, clock);
		write_control(WFSYS_DEBUG_CONTROL, clock | WFSYS_DEBUG_CLEAR);
		write_control(WFSYS_DEBUG_CONTROL, clock);
		uint32_t configured = (control & ~WFSYS_DEBUG_FIELDS) |
		    WFSYS_DEBUG_THRESHOLD | WFSYS_DEBUG_ENABLE;
		write_control(WFSYS_DEBUG_CONTROL, configured);
		write_control(WFSYS_DEBUG_BUSY, busy | WFSYS_DEBUG_BUSY_MASK);
		uint32_t actual = read_status(WFSYS_DEBUG_CONTROL);
		uint32_t actual_busy = read_status(WFSYS_DEBUG_BUSY);
		con_hex2("LAPIS WIFI", "WM_DEBUG_CTL=", actual, " WM_DEBUG_BUSY=", actual_busy);
		if ((read_status(WFSYS_BUS_TIMEOUT) & WFSYS_BUS_TIMEOUT_MASK) == WFSYS_BUS_TIMEOUT_VALUE &&
		    (actual & WFSYS_DEBUG_FIELDS) == (configured & WFSYS_DEBUG_FIELDS) &&
		    (actual_busy & WFSYS_DEBUG_BUSY_MASK)) {
			log_wfsys_bus_status("LAPIS WIFI before WM release");
			try_wfsys_monitor();
		} else {
			con_str("LAPIS WIFI", "ROM test skipped: WM debug setup did not latch");
		}

		write_control(WFSYS_DEBUG_BUSY, busy);
		write_control(WFSYS_DEBUG_CONTROL, control);
		if (((read_status(WFSYS_DEBUG_CONTROL) ^ control) & WFSYS_DEBUG_FIELDS) ||
		    ((read_status(WFSYS_DEBUG_BUSY) ^ busy) & WFSYS_DEBUG_BUSY_MASK)) {
			con_str("LAPIS WIFI", "WM debug control restore could not be verified");
			dual_power_reboot();
		}
	} else {
		con_str("LAPIS WIFI", "ROM test skipped: WM debug remap did not latch");
	}

	write_control(WFSYS_DEBUG_REMAP, remap);
	write_control(WFSYS_BUS_TIMEOUT, timeout);
	if (read_status(WFSYS_DEBUG_REMAP) != remap ||
	    ((read_status(WFSYS_BUS_TIMEOUT) ^ timeout) & WFSYS_BUS_TIMEOUT_MASK)) {
		con_str("LAPIS WIFI", "WM debug window restore could not be verified");
		dual_power_reboot();
	}
	con_str("LAPIS WIFI", "original WM timeout and debug window verified");
}
#endif

static void try_wfsys_rom(void)
{
	con_str("LAPIS WIFI", "checking LK WLAN firmware in EMI");
	uint32_t crc = firmware_crc();
	con_hex2("LAPIS WIFI", "firmware_crc=", crc, " expected=", LAPIS_WIFI_ROM_CRC);
	if (crc != LAPIS_WIFI_ROM_CRC) {
		con_str("LAPIS WIFI", "ROM test skipped: firmware CRC differs");
		return;
	}

#ifdef LAPIS_WIFI_DDR_SLEEP_PROBE
	uint32_t ddr_sleep = read_status(CONNSYS_EMI_CTL_0);
	con_hex2("LAPIS WIFI DDR sleep probe", "before WM=", ddr_sleep, 0, 0);
	if (ddr_sleep == 0xdeadfeedu || ddr_sleep == UINT32_MAX ||
	    !(ddr_sleep & CONNSYS_EMI_SLPPROT_DDR)) {
		con_str("LAPIS WIFI", "ROM test skipped: DDR sleep setting did not hold");
		return;
	}
#endif

	uint32_t peri = read_status(WFSYS_PERI_REMAP);
	con_hex2("LAPIS WIFI", "MCU_EMI_REMAP=", read_status(WFSYS_EMI_REMAP),
	    " WF_PERI_REMAP=", peri);
	con_hex2("LAPIS WIFI", "EMI_LOCK=", read_status(WFSYS_EMI_LOCK),
	    " EMI_MODE=", read_status(WFSYS_EMI_MODE));

	/* Android reports zero for the MCU EMI register even with WLAN up.
	 * Its peripheral remap matches the 0x1000 field in mt6878_pos_gen.c. */
	uint32_t field = peri & WFSYS_REMAP_MASK;
	if (field != WFSYS_PERI_LK && field != WFSYS_PERI_ANDROID) {
		con_str("LAPIS WIFI", "ROM test skipped: unexpected peripheral remap");
		return;
	}

	if (field != WFSYS_PERI_ANDROID)
		write_control(WFSYS_PERI_REMAP, (peri & ~WFSYS_REMAP_MASK) | WFSYS_PERI_ANDROID);
	uint32_t active = read_status(WFSYS_PERI_REMAP);
	con_hex("LAPIS WIFI WF_PERI_REMAP active", active);
	if ((active & WFSYS_REMAP_MASK) == WFSYS_PERI_ANDROID) {
#ifdef LAPIS_WIFI_VENDOR_STARTUP_PROBE
		try_wfsys_vendor_monitor();
#else
		try_wfsys_monitor();
#endif
	} else {
		con_str("LAPIS WIFI", "ROM test skipped: peripheral remap did not latch");
	}

	if (field != WFSYS_PERI_ANDROID)
		write_control(WFSYS_PERI_REMAP, peri);
	uint32_t restored = read_status(WFSYS_PERI_REMAP);
	con_hex("LAPIS WIFI WF_PERI_REMAP restored", restored);
	if ((restored & WFSYS_REMAP_MASK) != field) {
		con_str("LAPIS WIFI", "peripheral remap restore could not be verified");
		dual_power_reboot();
	}
}
#endif

/* Use the power/sleep handshake from MediaTek's soc7_0.c. The probe only
 * runs from the observed cold state and leaves the WM CPU in reset. */
static void try_wfsys_power(uint32_t top, uint32_t reset, uint32_t sleep,
    uint32_t states)
{
	const uint32_t protect_mask = WFSYS_SLEEP_PROTECT | WFSYS_DMA_PROTECT;
	uint32_t control = read_status(WFSYS_SLEEP_CONTROL);
	con_hex("LAPIS WIFI WF_SLP_CTL", control);
	if ((top & WFSYS_TOP_REQUEST) || (reset & 1u) ||
	    (states & WFSYS_BUS_RESET_N) ||
	    (sleep & protect_mask) != protect_mask) {
		con_str("LAPIS WIFI", "power test skipped: initial WFSYS state differs");
		return;
	}

#ifdef LAPIS_WIFI_ROM_CRC
	struct wfsys_clocks clocks;
	if (!prepare_rom_clocks(&clocks)) {
		con_str("LAPIS WIFI", "ROM test skipped: CONNSYS clocks unavailable");
		restore_rom_clocks(&clocks);
		return;
	}
#ifdef LAPIS_WIFI_ATF_REMAP_PROBE
	uint32_t crc = firmware_crc();
	con_hex2("LAPIS WIFI ATF EMI", "firmware CRC=", crc,
	    " expected=", LAPIS_WIFI_ROM_CRC);
	if (crc != LAPIS_WIFI_ROM_CRC) {
		con_str("LAPIS WIFI", "ATF EMI test skipped: firmware CRC differs");
		restore_rom_clocks(&clocks);
		return;
	}
	uint32_t remap_before = read_status(WFSYS_EMI_REMAP);
	uint32_t remap_status = request_atf_emi_remap();
	con_hex2("LAPIS WIFI ATF EMI", "status=", remap_status,
	    " mirror before=", remap_before);
	con_hex2("LAPIS WIFI ATF EMI", "mirror after=", read_status(WFSYS_EMI_REMAP), 0, 0);
	if (remap_status) {
		con_str("LAPIS WIFI", "ATF EMI test stopped: firmware reported an error");
		restore_rom_clocks(&clocks);
		dual_power_reboot();
	}
#endif
#ifdef LAPIS_WIFI_PLATFORM_CONTROLS
	uint32_t saved_platform[PLATFORM_CONTROL_COUNT];
	for (unsigned i = 0; i < PLATFORM_CONTROL_COUNT; i++)
		saved_platform[i] = read_status(platform_controls[i].address);
	if (!set_platform_controls(saved_platform, 0)) {
		con_str("LAPIS WIFI", "ROM test skipped: platform controls did not latch");
		restore_platform_controls(saved_platform);
		restore_rom_clocks(&clocks);
#ifdef LAPIS_WIFI_ATF_REMAP_PROBE
		dual_power_reboot();
#endif
		return;
	}
#endif
#if defined(LAPIS_WIFI_ADIE_ID_READ) && !defined(LAPIS_QEMU)
	/* after the SPI master's sleep-top setup, as conninfra's spi_master_cfg runs before a_die_cfg (the first try,
	 * at the handoff, read 0 with the reset released) */
#ifdef LAPIS_WIFI_RC_PROBE
	adie_clock_probe();
#else
	(void)read_adie_id();
#endif
#endif
#ifdef LAPIS_WIFI_CONNINFRA_ACK_PROBE
	uint32_t off_ctl = read_status(CONNINFRA_OFF_POWER_CTL);
	uint32_t off_ack = read_status(CONNINFRA_OFF_POWER_ACK);
	int ack_test = !(off_ctl & 0xffff0000u) &&
	    (off_ctl & CONNINFRA_OFF_ACK_MASK) &&
	    (off_ack & CONNINFRA_OFF_ACKS) == CONNINFRA_OFF_ACKS;
	if (!(off_ctl & CONNINFRA_OFF_ACK_MASK)) {
		con_str("LAPIS WIFI", "INFRA_OFF ACK checks already enabled");
	} else if (!ack_test) {
		con_str("LAPIS WIFI", "INFRA_OFF ACK test skipped: unexpected shared power state");
	} else {
		con_str("LAPIS WIFI", "enabling vendor INFRA_OFF ACK checks");
		if (!set_conninfra_ack_mask(0)) {
			con_str("LAPIS WIFI", "INFRA_OFF ACK control did not latch");
			dual_power_reboot();
		}
	}
#endif
#endif

#ifdef LAPIS_WIFI_DDR_TIMEOUT_PROBE
	int ddr_test = start_ddr_timeout_probe();
	int ddr_update_seen = ddr_test &&
	    (ddr_timer_limit & CONNSYS_EMI_DDR_TIMER_FIELDS) == CONNSYS_EMI_DDR_LIMIT_VENDOR &&
	    ddr_timer_active != 0xdeadfeedu &&
	    ddr_timer_active != UINT32_MAX && (ddr_timer_active & CONNSYS_EMI_DDR_UPDATE);
#endif
	con_str("LAPIS WIFI", "requesting WFSYS power with WM reset asserted");
	if (control & 1u)
		write_control(WFSYS_SLEEP_CONTROL, control & ~1u);
	uint32_t request = (top & 0xffffu) | WFSYS_TOP_REQUEST;
#ifdef LAPIS_WIFI_VENDOR_STARTUP_PROBE
	request &= ~WFSYS_POWER_ACK_MASK;
#endif
	write_control(WFSYS_TOP_POWER, WFSYS_POWER_KEY | request);
	uint32_t requested = read_status(WFSYS_TOP_POWER);
	con_hex2("LAPIS WIFI", "WF_TOP_REQUEST=", request, " readback=", requested);

	int bus_up = wait_status(CONNSYS_POWER_STATES, WFSYS_BUS_RESET_N, WFSYS_BUS_RESET_N);
	int bus_open = bus_up && wait_status(WFSYS_SLEEP_STATUS, WFSYS_SLEEP_PROTECT, 0);
	con_hex2("LAPIS WIFI", "POWER_ON_STATES=", read_status(CONNSYS_POWER_STATES),
	    " ON_SLP_STA=", read_status(WFSYS_SLEEP_STATUS));
	con_hex2("LAPIS WIFI", "bus_reset_released=", bus_up, " bus_protection_clear=", bus_open);
	if (bus_open) {
		const uint32_t dma_mask = (1u << 23) | (1u << 21);
		int dma_open = wait_status(WFSYS_DMA_STATUS, dma_mask, 0);
		con_hex("LAPIS WIFI WF_DMA_SLP_STA", read_status(WFSYS_DMA_STATUS));
		if (dma_open) {
			uint32_t version = read_status(WFSYS_IP_VERSION);
			con_hex("LAPIS WIFI WF_IP_VERSION", version);
#ifdef LAPIS_WIFI_ROM_CRC
			if ((requested ^ request) & WFSYS_POWER_ACK_MASK)
				con_str("LAPIS WIFI", "ROM test skipped: power ACK control did not latch");
#ifdef LAPIS_WIFI_DDR_TIMEOUT_PROBE
			else if (!ddr_update_seen)
				con_str("LAPIS WIFI", "ROM test skipped: DDR timer update not observed");
#endif
			else if (version == 0x02040300u)
				try_wfsys_rom();
#endif
		}
	}

	con_str("LAPIS WIFI", "restoring WFSYS protection and power");
	write_control(WFSYS_SLEEP_CONTROL, control | 1u);
	int protected = wait_status(WFSYS_SLEEP_STATUS, protect_mask, sleep & protect_mask);
	write_control(WFSYS_TOP_POWER, WFSYS_POWER_KEY | (top & 0xffffu));
	int powered_off = wait_status(CONNSYS_POWER_STATES, WFSYS_BUS_RESET_N, 0);
	if (protected && powered_off)
		write_control(WFSYS_SLEEP_CONTROL, control);
	con_hex2("LAPIS WIFI", "POWER_OFF_STATES=", read_status(CONNSYS_POWER_STATES),
	    " OFF_SLP_STA=", read_status(WFSYS_SLEEP_STATUS));
	if (protected && powered_off &&
	    (read_status(WFSYS_TOP_POWER) & WFSYS_TOP_REQUEST) == 0 &&
	    ((read_status(WFSYS_TOP_POWER) ^ top) & WFSYS_POWER_ACK_MASK) == 0 &&
	    read_status(WFSYS_SLEEP_CONTROL) == control &&
	    wait_status(WFSYS_SLEEP_STATUS, protect_mask, sleep & protect_mask) &&
	    (read_status(WFSYS_CPU_RESET) & 1u) == 0) {
		con_str("LAPIS WIFI", "original WFSYS state verified");
#ifdef LAPIS_WIFI_DDR_TIMEOUT_PROBE
		if (ddr_test)
			finish_ddr_timeout_probe();
#endif
#ifdef LAPIS_WIFI_ROM_CRC
#ifdef LAPIS_WIFI_CONNINFRA_ACK_PROBE
		if (ack_test && !set_conninfra_ack_mask(off_ctl & CONNINFRA_OFF_ACK_MASK)) {
			con_str("LAPIS WIFI", "INFRA_OFF ACK control restore could not be verified");
			dual_power_reboot();
		}
#endif
#ifdef LAPIS_WIFI_PLATFORM_CONTROLS
		restore_platform_controls(saved_platform);
#endif
		restore_rom_clocks(&clocks);
#endif
#ifdef LAPIS_WIFI_DDR_TIMEOUT_PROBE
		if (ddr_test) {
			con_clear(BLUE);
			con_str("DDR timer", wm_rom_summary());
			con_hex2("DDR timer", "limit step=", ddr_timer_limit, " active=", ddr_timer_active);
			con_hex2("DDR timer", "first address=", ddr_first_addr, " final PC=", ddr_final_pc);
			con_str("DDR timer", "Photograph this result before Power");
			dual_power_reboot();
		}
#endif
#ifdef LAPIS_WIFI_ATF_REMAP_PROBE
		con_clear(BLUE);
		con_str("ATF EMI", wm_rom_summary());
		con_hex2("ATF EMI", "service status=", remap_status,
		    " mirror at setup=", remap_before);
#ifdef LAPIS_WIFI_READY_PROBE
		con_str("WLAN", wlan_ready_summary());
		con_hex2("WLAN", "before=", wlan_ready_before, " last=", wlan_ready_value);
#endif
#ifdef LAPIS_WIFI_HOST_OWN_PROBE
		if (wlan_owner_checked) {
			con_hex2("OWN", "before=", wlan_owner_before, " active=", wlan_owner_host);
			con_hex("OWN after", wlan_owner_after);
		}
#endif
#ifdef LAPIS_WIFI_RING_PROBE
		con_str("WFDMA", wfdma_ring_summary());
#endif
#ifdef LAPIS_WIFI_DMA_PROBE
		con_str("WFDMA", wfdma_dma_summary());
		con_hex2("DMA", "tx=", wfdma_tx_status, " rx=", wfdma_rx_status);
		if (wfdma_has_reply)
			con_hex("Firmware status", wfdma_fw_status);
#endif
#ifdef LAPIS_WIFI_RX2_TRACE
		con_hex("RX2 complete", wfdma_rx2_done);
#endif
#ifdef LAPIS_WIFI_CAPABILITY_PROBE
		con_str("WLAN", wfdma_cap_summary());
		con_hex2("Caps", "elements=", wfdma_cap_elements, " tags=", wfdma_cap_tags);
#endif
#ifdef LAPIS_WIFI_BASIC_CONFIG_PROBE
		report_wfdma_basic_config();
#endif
#ifdef LAPIS_WIFI_SCAN_PROBE
		con_str("WLAN", wfdma_scan_summary());
		con_hex2("Scan", "state=", wfdma_scan_event, " beacons=", wfdma_scan_beacons);
#endif
		dual_power_reboot();
#endif
		return;
	}

	con_str("LAPIS WIFI", "WFSYS restore could not be verified");
	dual_power_reboot();
}
#endif

/* The WFSYS status registers are in the CONNSYS always-on region.
 * Follow the AP-to-CONNSYS access prerequisites used by mt6878_pos_gen.c.
 * The WLAN core and DMA windows may still be powered down. */
static void read_wfsys_status(uint32_t power, uint32_t infra1, uint32_t mcu)
{
	const uint32_t required = (3u << 30) | 1u;
	const uint32_t blocked = (1u << 4) | (1u << 1);
	if ((power & required) != required || (power & blocked) ||
	    (infra1 & (1u << 12)) || (mcu & 1u)) {
		con_str("LAPIS WIFI", "WFSYS status skipped: AP access prerequisites absent");
		return;
	}

	con_str("LAPIS WIFI", "reading CONNSYS always-on WFSYS status");
	uint32_t top = read_status(WFSYS_TOP_POWER);
	uint32_t reset = read_status(WFSYS_CPU_RESET);
	uint32_t sleep = read_status(WFSYS_SLEEP_STATUS);
	uint32_t states = read_status(CONNSYS_POWER_STATES);
	con_hex2("LAPIS WIFI", "WF_TOP_PWR=", top, " WF_CPU_RST=", reset);
	con_hex2("LAPIS WIFI", "WF_SLP_STA=", sleep, " CONN_PWR_STATES=", states);
	con_hex2("LAPIS WIFI", "top_on_req=", (top >> 7) & 1u, " wm_reset_n=", reset & 1u);
	con_hex2("LAPIS WIFI", "wf_off_hreset_n=", (states >> 30) & 1u,
	    " wf_sleep_prot=", (sleep >> 29) & 5u);
#ifdef LAPIS_WIFI_POWER_PROBE
	try_wfsys_power(top, reset, sleep, states);
#endif
}
#endif

void shim_main(uint64_t dtb, uint64_t el_mask)
{
	(void)dtb;
	(void)el_mask;
	con_clear(BLUE);
	con_str("LAPIS WIFI", "CONNSYS state at LK handoff");
#if defined(LAPIS_WIFI_PMIC_READ) && !defined(LAPIS_QEMU)
	log_consys_pmic("connectivity rails and clock buffer at the LK handoff");
	log_consys_rails();
#endif
#if defined(LAPIS_WIFI_RAIL_ENABLE) && !defined(LAPIS_QEMU)
	enable_consys_rails();
	log_consys_rails();
#endif
#if defined(LAPIS_WIFI_PMIC_ENABLE) && !defined(LAPIS_QEMU)
	enable_consys_pmic();
	log_consys_pmic("after setting Android's Wi-Fi-on bits");
#endif
#ifdef LAPIS_WIFI_SCAN_BSS_PROBE
	con_str("LAPIS WIFI", "WLAN WFDMA BSS only probe");
#elif defined(LAPIS_WIFI_IDLE_CAP_CONTROL)
	con_str("LAPIS WIFI", "WLAN WFDMA ten-second no-scan capability control");
#elif defined(LAPIS_WIFI_WM_LIVENESS_IDLE_CONTROL)
	con_str("LAPIS WIFI", "WLAN WFDMA WM liveness idle comparison");
#elif defined(LAPIS_WIFI_BEFORE_SCAN_RESET_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA pre-scan reset checkpoint");
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_WM_EXCEPTION_PROBE)
#ifdef LAPIS_WIFI_SCAN_DISPATCH_WM_LR_PROBE
	con_str("LAPIS WIFI", "WLAN WFDMA scan with WM link history");
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_NO_RESUME_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan without BSS resume");
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_WM_BUS_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with WM bus latches");
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_WM_SRAM_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with WM SRAM capture");
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_WM_SCRATCH_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with WM shared memory capture");
#elif defined(LAPIS_WIFI_MT6631_TOP_CLOCK_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with MT6631 top clock");
#elif defined(LAPIS_WIFI_MT6631_ID_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with stock MT6631 identity");
#elif defined(LAPIS_WIFI_MT6631_SPI_PROFILE_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with MT6631 SPI profile");
#elif defined(LAPIS_WIFI_RF_CLOCK_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with Android RF clocks");
#else
	con_str("LAPIS WIFI", "WLAN WFDMA scan WM exception screen");
#endif
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_WM_CALLER_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan WM caller");
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_WM_WORD_PROBE)
#ifdef LAPIS_WIFI_SCAN_DISPATCH_PC_IDLE_PROBE
	con_str("LAPIS WIFI", "WLAN WFDMA idle WM entry word");
#else
	con_str("LAPIS WIFI", "WLAN WFDMA scan WM entry word");
#endif
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_PC_SAMPLES_PROBE)
#ifdef LAPIS_WIFI_SCAN_DISPATCH_PC_IDLE_PROBE
	con_str("LAPIS WIFI", "WLAN WFDMA idle WM PC samples");
#else
	con_str("LAPIS WIFI", "WLAN WFDMA scan WM PC samples");
#endif
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_PC_IDLE_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA idle WM PC checkpoint");
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_PC_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan WM PC checkpoint");
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_RESUME_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan RX after BSS resume checkpoint");
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_RX_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan RX descriptor checkpoint");
#elif defined(LAPIS_WIFI_SCAN_DISPATCH_TX_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan TX completion checkpoint");
#elif defined(LAPIS_WIFI_AFTER_SCAN_RESET_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan dispatch reset checkpoint");
#elif defined(LAPIS_WIFI_WM_LIVENESS_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA WM liveness scan comparison");
#elif defined(LAPIS_WIFI_SCAN_CCIF_ACK_ONCE_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with one CCIF log acknowledgment");
#elif defined(LAPIS_WIFI_SCAN_CCIF_LOG_DIAG)
#if !defined(LAPIS_WIFI_STOCK_FIRST_SCAN_ADDR_PROBE) || !defined(LAPIS_WIFI_SLEEPY_SCAN_DIAG) || !defined(LAPIS_WIFI_DMA_PROBE)
#error "CCIF status comparison requires the tested first-scan diagnosis baseline"
#endif
	con_str("LAPIS WIFI", "WLAN WFDMA scan with read-only CCIF log status diagnostics");
#elif defined(LAPIS_WIFI_STOCK_FIRST_SCAN_ADDR_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA first scan address and flags comparison");
#elif defined(LAPIS_WIFI_STOCK_BSS0_NOTIFY_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with isolated BSS 0 suspend and resume");
#elif defined(LAPIS_WIFI_STOCK_STA_PS_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with stock mode-2 profile");
#elif defined(LAPIS_WIFI_SLEEPY_SCAN_DIAG)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with sleepy status diagnostics");
#elif defined(LAPIS_WIFI_HOST_AIS_MAC_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with verified host AIS address");
#elif defined(LAPIS_WIFI_CAP_MAC_CLASS_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with capability MAC classification");
#elif defined(LAPIS_WIFI_STOCK_BSS4_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with stock temporary BSS 4");
#elif defined(LAPIS_WIFI_STOCK_RRM_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with stock AIS RRM");
#elif defined(LAPIS_WIFI_STOCK_CHANNEL_LIST_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA with stock scan channel list");
#elif defined(LAPIS_WIFI_CAP_CHECKPOINT_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA capability stage checkpoints");
#elif defined(LAPIS_WIFI_POST_SCAN_CAP_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with post-scan capability control");
#elif defined(LAPIS_WIFI_SCAN_RX_ACK_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with stock stale IRQ acknowledgement");
#elif defined(LAPIS_WIFI_SCAN_RX_STATE_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA scan with RX ring state snapshots");
#elif defined(LAPIS_WIFI_SCAN_STOCK_TWO_FEATURES_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA with two stock scan features");
#elif defined(LAPIS_WIFI_SCAN_FW_LOG_STARTUP_BYTES_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA RF policy scan with direct startup log bytes");
#elif defined(LAPIS_WIFI_SCAN_FW_LOG_LIFECYCLE_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA RF policy scan with log lifecycle snapshots");
#elif defined(LAPIS_WIFI_SCAN_FW_LOG_EARLY_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA RF policy scan with early EnableDbgLog");
#elif defined(LAPIS_WIFI_SCAN_FW_LOG_ENABLE_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA RF policy scan with EnableDbgLog");
#elif defined(LAPIS_WIFI_SCAN_FW_LOG_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA RF policy scan with firmware log snapshots");
#elif defined(LAPIS_WIFI_SCAN_RF_POLICY_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA RF policy plus directed scan probe");
#elif defined(LAPIS_WIFI_PHY_RESTORE_PROBE)
#ifdef LAPIS_WIFI_SCAN_DIRECTED_PROBE
	con_str("LAPIS WIFI", "WLAN WFDMA PHY restore plus directed scan probe");
#else
	con_str("LAPIS WIFI", "WLAN WFDMA PHY restore plus passive scan probe");
#endif
#elif defined(LAPIS_WIFI_PHY_FEM_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA FEM and PHY calibration probe");
#elif defined(LAPIS_WIFI_PHY_CAL_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA PHY calibration plus passive scan probe");
#elif defined(LAPIS_WIFI_SCAN_NVRAM_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA NVRAM plus passive scan probe");
#elif defined(LAPIS_WIFI_SCAN_DOMAIN_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA domain plus passive scan probe");
#elif defined(LAPIS_WIFI_SCAN_DIRECTED_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA directed 2.4 GHz scan probe");
#elif defined(LAPIS_WIFI_SCAN_PROBE) && defined(LAPIS_WIFI_BASIC_CONFIG_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA Basic Config plus scan probe");
#elif defined(LAPIS_WIFI_SCAN_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA passive scan retry");
#elif defined(LAPIS_WIFI_BASIC_CONFIG_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA Basic Config probe");
#elif defined(LAPIS_WIFI_CAPABILITY_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA capability probe");
#elif defined(LAPIS_WIFI_RX2_TRACE)
	con_str("LAPIS WIFI", "WLAN WFDMA RX2 result probe");
#elif defined(LAPIS_WIFI_DMA_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA active probe");
#elif defined(LAPIS_WIFI_RING_PROBE)
	con_str("LAPIS WIFI", "WLAN WFDMA ring probe");
#elif defined(LAPIS_WIFI_HOST_OWN_PROBE)
	con_str("LAPIS WIFI", "WLAN host ownership probe");
#elif defined(LAPIS_WIFI_READY_PROBE)
	con_str("LAPIS WIFI", "WLAN Ready direct probe");
#endif
#ifdef LAPIS_QEMU
	con_str("LAPIS WIFI", "hardware registers unavailable in QEMU");
#else
#ifdef LAPIS_WIFI_DMA_PROBE
	wlan_handoff_fdt = (uintptr_t)dtb;
#endif
	uint32_t power = read_status(SPM_CONN_PWR_CON);
	uint32_t infra0 = read_status(INFRA_PROTECT_READY_0);
	uint32_t infra1 = read_status(INFRA_PROTECT_READY_1);
	uint32_t mcu = read_status(MCU_PROTECT_READY);

	con_hex("LAPIS WIFI CONN_PWR_CON", power);
	con_hex2("LAPIS WIFI", "INFRA_RDY0=", infra0, " INFRA_RDY1=", infra1);
	con_hex("LAPIS WIFI MCU_PROTECT_RDY", mcu);
	con_hex2("LAPIS WIFI", "power_ack=", power >> 30, " ap_reset_n=", power & 1u);
	con_hex2("LAPIS WIFI", "isolated=", (power >> 1) & 1u, " bus_clk_off=", (power >> 4) & 1u);
	con_hex2("LAPIS WIFI", "AP2CONN_rx_prot=", mcu & 1u, " tx_prot=", (infra1 >> 12) & 1u);
	con_hex2("LAPIS WIFI", "CONN2AP_rx_prot=", (infra0 >> 8) & 1u, " tx_prot=", (mcu >> 1) & 1u);
	read_wfsys_status(power, infra1, mcu);
#endif
	con_str("LAPIS WIFI", "preflight complete");
}

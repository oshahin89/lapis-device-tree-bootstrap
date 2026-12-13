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
 */
#include <pexpert/pexpert.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <sys/systm.h>
#include <machine/machine_routines.h>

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
	ccci_smc(LAPIS_MD_POWER_CONFIG, LAPIS_MD_KERNEL_BOOT_UP, &r);
	printf("LAPIS MODEM POWER: set MD boot slave: ret=%#llx boot_status_0=%#llx boot_status_1=%#llx boot_slave=%#llx\n",
	    r.a0, r.a1, r.a2, r.a3);
	for (int t = 0; t <= 600; t++) {
		ccci_smc(LAPIS_MD_POWER_CONFIG, LAPIS_MD_BOOT_STATUS, &r);
		if (r.a0 != last.a0 || r.a1 != last.a1 || r.a2 != last.a2 || t == 600) {
			printf("LAPIS MODEM POWER: +%d00 ms: boot_ret=%#llx status_0=%#llx status_1=%#llx%s\n", t, r.a0, r.a1, r.a2,
			    (uint32_t)r.a1 == 0x544300f1U ? " (booted)" : "");
			last = r;
		}
		delay_for_interval(100, NSEC_PER_MSEC);
	}
	SAY_REGS("after 60 s");
	printf("LAPIS MODEM POWER: done\n");
#undef SAY_REGS
}

static void
modem_state_thread(void *arg, wait_result_t wr)
{
	(void)wr;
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
	if (kernel_thread_start(modem_state_thread, enabled == 3 ? (void *)3 : enabled == 2 ? (void *)1 : NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
		printf(enabled == 3 ? "LAPIS MODEM POWER: at 20 s: Android's power cycle, then the start call, then the status\n" : enabled == 2 ? "LAPIS MODEM BOOT: at 20 s: the start call if the modem waits (0x544300F0), then its status\n" :
		    "LAPIS MODEM STATE: will ask ATF at 20 s and 40 s (read-type questions only)\n");
	}
}

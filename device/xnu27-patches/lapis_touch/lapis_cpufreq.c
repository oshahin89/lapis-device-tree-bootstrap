/*
 * Lapis CPU frequency for the hakios xnu-12377 kernel (iOS 27 track; device/xnu27-patches/apply.py 13).
 *
 * MT6878's DVFS is MCUPM firmware's, driven through the "performance-controller" registers in CSRAM (0x11bc00):
 * one block of 0x120 bytes a domain, domain 0 (cpu0..3, A55) at 0x11bc10 and domain 1 (cpu4..7, A78) at 0x11bd30.
 * The layout is Android's own mediatek-cpufreq-hw.ko (its offset table: LUT 0x00, FREQ_ENABLE 0x84,
 * FREQ_PERF_STATE 0x88, FREQ_HW_STATE 0x8c, EM power 0x90, latency 0x114). Out of LK only domain 0 is enabled;
 * domain 1 has its table (2600..1400 MHz) but its PLL is off, and the big cores run at ~25 MHz from the crystal
 * (tools/lapis_shim/tcpu.c). Android's mtk_cpufreq_hw_cpu_init() enables a domain by writing 1 to FREQ_ENABLE and
 * waiting up to 300 ms for FREQ_HW_STATE & 3 == 3; requests are a LUT index in FREQ_PERF_STATE. This does the same
 * for both domains once at boot (the firmware sets PLL and voltage), then asks for a fixed index: there is no
 * governor and no thermal policy of ours, so the default is moderate.
 *
 * Boot-args: lapisbig=1 (on); lapisbig_idx=N the big domain's LUT index (default 6), lapislittle_idx=N the
 * little one's (default: left as it is).
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <kern/clock.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>

extern vm_offset_t ml_io_map(vm_offset_t, vm_size_t);

void hakios_lapis_cpufreq_init(void);

#define CF_CSRAM_PA     0x0011bc00u
#define CF_CSRAM_SIZE   0x1400u
#define CF_DOM0         0x010u
#define CF_DOM1         0x130u
#define CF_LUT          0x000u
#define CF_ENABLE       0x084u
#define CF_PERF         0x088u
#define CF_HW_STATE     0x08cu
#define CF_LUT_ENTRIES  32u

static vm_offset_t cf;

static uint32_t
cf_rd(uint32_t off)
{
	uint32_t v = *(volatile uint32_t *)(cf + off);
	__asm__ volatile("dmb oshld" ::: "memory");
	return v;
}

static void
cf_wr(uint32_t off, uint32_t value)
{
	__asm__ volatile("dmb oshst" ::: "memory");
	*(volatile uint32_t *)(cf + off) = value;
	__asm__ volatile("dsb osh" ::: "memory");
}

/* the LUT's entries in MHz ([11:0]), until the first 0; how many there are */
static unsigned
cf_lut(uint32_t dom, char *text, size_t size)
{
	unsigned n = 0, at = 0;

	for (; n < CF_LUT_ENTRIES; n++) {
		uint32_t mhz = cf_rd(dom + CF_LUT + n * 4) & 0xfffu;
		if (mhz == 0) {
			break;
		}
		if (at < size) {
			at += (unsigned)snprintf(text + at, size - at, "%s%u", n ? " " : "", mhz);
		}
	}
	return n;
}

static void
cf_domain(const char *name, uint32_t dom, int index)
{
	char lut[200] = "";
	unsigned entries = cf_lut(dom, lut, sizeof(lut));
	uint32_t enable = cf_rd(dom + CF_ENABLE), state = cf_rd(dom + CF_HW_STATE);

	printf("LAPIS CPUFREQ: %s: enable %#x perf %u hw_state %#x, LUT (MHz) %s\n", name, enable, cf_rd(dom + CF_PERF),
	    state, lut);
	if (entries == 0) {
		printf("LAPIS CPUFREQ: %s: no table: left alone\n", name);
		return;
	}
	if ((state & 3) != 3) {
		/* mtk_cpufreq_hw_cpu_init(): FREQ_ENABLE = 1, then FREQ_HW_STATE & 3 == 3 within 300 ms */
		cf_wr(dom + CF_ENABLE, 1);
		for (unsigned ms = 0; ms < 300 && ((state = cf_rd(dom + CF_HW_STATE)) & 3) != 3; ms++) {
			delay(1000);
		}
		printf("LAPIS CPUFREQ: %s: enable written: enable %#x hw_state %#x%s\n", name, cf_rd(dom + CF_ENABLE), state,
		    (state & 3) == 3 ? "" : " -- NOT enabled, nothing asked");
		if ((state & 3) != 3) {
			return;
		}
	}
	if (index >= 0) {
		if ((unsigned)index >= entries) {
			index = (int)entries - 1;
		}
		cf_wr(dom + CF_PERF, (uint32_t)index);
		delay(5000);
		printf("LAPIS CPUFREQ: %s: asked for LUT %d (%u MHz): perf %u hw_state %#x\n", name, index,
		    cf_rd(dom + CF_LUT + (uint32_t)index * 4) & 0xfffu, cf_rd(dom + CF_PERF), cf_rd(dom + CF_HW_STATE));
	}
}

void
hakios_lapis_cpufreq_init(void)
{
	int enabled = 0, big = 6, little = -1;

	if (!PE_parse_boot_argn("lapisbig", &enabled, sizeof(enabled)) || enabled == 0) {
		return;
	}
	(void)PE_parse_boot_argn("lapisbig_idx", &big, sizeof(big));
	(void)PE_parse_boot_argn("lapislittle_idx", &little, sizeof(little));
	cf = ml_io_map(CF_CSRAM_PA, CF_CSRAM_SIZE);
	if (cf == 0) {
		printf("LAPIS CPUFREQ: CSRAM map failed\n");
		return;
	}
	cf_domain("little (cpu0-3)", CF_DOM0, little);
	cf_domain("big (cpu4-7)", CF_DOM1, big);
}

/*
 * Lapis buttons for the hakios xnu-12377 kernel (iOS 27 track; device/xnu27-patches/apply.py 9): the iOS 16
 * driver (device/xnu-lapis/driver/sweet_lapis_keys.c) posting to hakios's queue (/dev/hakios-touch, read by
 * backboardd) as HAKIOS_BUTTON_LOCK / VOLUME_UP / VOLUME_DOWN.
 *
 * Measured on the phone (device/lapis_keys_bringup.md):
 *   power, volume up  MT6363 PMIC (SPMI slave 4) TOPSTATUS 0x1e, bit 1 / bit 3, clear while down, read through
 *                     PMIF SWINF channel 2 at 0x1cc04880 like the stock spmi-mtk-pmif.ko
 *   volume down       gpio-keys GPIO 54, active low; the SoC keypad kp@1c00e000 also sees it
 * No interrupts: a thread looks every 20 ms; a key changes after two equal reads. A source that reads "down"
 * when the driver starts is ignored, so a wrong bit cannot hold a key forever. Boot-arg lapiskeys=1.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <kern/locks.h>
#include <kern/sched_prim.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>
#include <sys/board/input.h>
#include <sys/conf.h>
#include <sys/uio.h>
#include <miscfs/devfs/devfs.h>
#include <sys/sysctl.h>

extern vm_offset_t ml_io_map(vm_offset_t, vm_size_t);
extern kern_return_t thread_terminate(thread_t);

void hakios_lapis_keys_init(void);

#define KEYS_GPIO_PA        0x10005000u
#define KEYS_GPIO_DI_32     0x210u          /* pins 32..63 */
#define KEYS_VOLDN_GPIO     (1u << 22)      /* GPIO 54 */
#define KEYS_KPD_PA         0x1c00e000u
#define KEYS_KP_MEM1        0x004u
#define KEYS_VOLDN_KP       (1u << 0)
#define KEYS_PMIF_PA        0x1cc04000u
#define KEYS_SW             (0x800u + 0x40u * 2u)   /* SWINF channel 2 */
#define SW_ACC              0x00u
#define SW_RDATA            0x14u
#define SW_VLDCLR           0x24u
#define SW_STA              0x28u
#define SW_FSM(sta)         (((sta) >> 1) & 7u)
#define PMIC_SID            4u
#define PMIC_TOPSTATUS      0x1eu
#define PMIC_PWRKEY         (1u << 1)
#define PMIC_HOMEKEY        (1u << 3)       /* "home" = KEY_VOLUMEUP on lapis */
#define KEYS_PERIOD_MS      20u
#define KEYS_LOG_LINES      30u

enum { K_POWER, K_VOLUP, K_VOLDN, K_COUNT };

static struct {
	vm_offset_t gpio, kpd, pmif;
	bool started;
	bool use_pmic, use_gpio, use_kp;
	bool down[K_COUNT], pending[K_COUNT];
	unsigned pmic_errors, logged;
} keys;

static int keys_sleep_chan;

static uint32_t
keys_rd(vm_offset_t base, uint32_t off)
{
	uint32_t v = *(volatile uint32_t *)(base + off);
	__asm__ volatile("dmb oshld" ::: "memory");
	return v;
}

static void
keys_wr(vm_offset_t base, uint32_t off, uint32_t value)
{
	__asm__ volatile("dmb oshst" ::: "memory");
	*(volatile uint32_t *)(base + off) = value;
	__asm__ volatile("dsb osh" ::: "memory");
}

static bool
pmif_wait(uint32_t fsm)
{
	for (unsigned i = 0; i < 2000; i++) {   /* ~2 ms */
		if (SW_FSM(keys_rd(keys.pmif, KEYS_SW + SW_STA)) == fsm) {
			return true;
		}
		delay(1);
	}
	return false;
}

/*
 * PMIF SWINF channel 2 is shared with lapis_wifi.c, which turns the consys rails on through it at boot: one
 * transaction at a time (a read of ours between its address and data writes would send its write elsewhere).
 */
static LCK_GRP_DECLARE(lapis_pmif_group, "lapis-pmif");
LCK_MTX_DECLARE(lapis_pmif_lock, &lapis_pmif_group);

/* One PMIC byte (extended register long read, 16-bit address). */
static bool
pmic_read_sid(uint32_t sid, uint32_t addr, uint8_t *out)
{
	bool ok = false;
	lck_mtx_lock(&lapis_pmif_lock);
	if (!pmif_wait(0)) {
		keys.pmic_errors++;
		goto done;
	}
	keys_wr(keys.pmif, KEYS_SW + SW_ACC,
	    (3u << 30) | (sid << 24) | (addr & 0xffffu));
	if (!pmif_wait(6)) {
		keys.pmic_errors++;
		goto done;
	}
	*out = (uint8_t)keys_rd(keys.pmif, KEYS_SW + SW_RDATA);
	keys_wr(keys.pmif, KEYS_SW + SW_VLDCLR, 1);
	ok = true;
done:
	lck_mtx_unlock(&lapis_pmif_lock);
	return ok;
}

static bool
pmic_read(uint32_t addr, uint8_t *out)
{
	return pmic_read_sid(PMIC_SID, addr, out);
}

static void
keys_wait_ms(unsigned ms)
{
	uint64_t deadline;
	clock_interval_to_deadline(ms, NSEC_PER_MSEC, &deadline);
	(void)assert_wait_deadline(&keys_sleep_chan, THREAD_UNINT, deadline);
	thread_block(THREAD_CONTINUE_NULL);
}

/* Raw state now; false = the source could not be read this time. */
static bool
keys_sample(bool now[K_COUNT])
{
	uint8_t top = 0xff;
	now[K_POWER] = now[K_VOLUP] = now[K_VOLDN] = false;
	if (keys.use_pmic) {
		if (!pmic_read(PMIC_TOPSTATUS, &top)) {
			return false;
		}
		now[K_POWER] = !(top & PMIC_PWRKEY);
		now[K_VOLUP] = !(top & PMIC_HOMEKEY);
	}
	if (keys.use_gpio && !(keys_rd(keys.gpio, KEYS_GPIO_DI_32) & KEYS_VOLDN_GPIO)) {
		now[K_VOLDN] = true;
	}
	if (keys.use_kp && !(keys_rd(keys.kpd, KEYS_KP_MEM1) & KEYS_VOLDN_KP)) {
		now[K_VOLDN] = true;
	}
	return true;
}


/*
 * The flashlight (k130; boot-arg lapistorch=1): an OCP8135B, two GPIOs (Android's live pinctrl maps, device ocp8135b):
 * ENM = GPIO 21 (torch), ENF = GPIO 155 (flash). Android's torch (dmesg, 2026-12-07): ENF low, ENM to its PWM function
 * (func1, PWM2) at 131/199 after a moment "high by full pwm"; off: both low. Here ENM is a plain output, high for any
 * level above 0 (the chip's own torch current, no PWM: ~100/66 of Android's), ENF always low -- never the flash.
 * Darwin's flashlight: libhakios-capture.dylib in cameracaptured writes the level (0..1000) to /dev/hakios-torch;
 * Control Center has the button when the device tree's /product/camera says "flash" (tools/lapis27_adt_flash.py).
 * The light goes off by itself after lapistorch_max_s seconds (default 600); asked anew (0, then more) it comes back.
 */
#define TORCH_ENM           21u
#define TORCH_ENF           155u
static bool torch_on_req;
static uint32_t torch_level, torch_max_s = 600;
static uint64_t torch_since;
static bool torch_ready, torch_timed_out;

static void
torch_pin(unsigned pin, bool high)
{
	uint32_t bank = (pin / 32) * 0x10, bit = 1u << (pin % 32), dout = keys_rd(keys.gpio, 0x100 + bank);
	/* (k131: read-modify-write of DOUT, as lapis_sound.c's au_pin_high drives the amps' resets -- proven; k130's
	 * DOUT_SET/CLR at +4/+8 is not known to exist here) */
	keys_wr(keys.gpio, 0x100 + bank, high ? (dout | bit) : (dout & ~bit));
}

static void
torch_setup(void)
{
	static const unsigned pins[] = { TORCH_ENF, TORCH_ENM };
	for (unsigned i = 0; i < 2; i++) {
		unsigned pin = pins[i];
		uint32_t bank = (pin / 32) * 0x10, bit = 1u << (pin % 32);
		uint32_t mode_off = 0x300 + (pin / 8) * 0x10, sh = (pin % 8) * 4;
		torch_pin(pin, false);
		keys_wr(keys.gpio, mode_off, keys_rd(keys.gpio, mode_off) & ~(0xfu << sh));    /* function 0 */
		keys_wr(keys.gpio, bank, keys_rd(keys.gpio, bank) | bit);                       /* output */
	}
	torch_ready = true;
	printf("LAPIS TORCH: ENM gpio%u ENF gpio%u outputs, low (mode %x/%x dir %x/%x)\n", TORCH_ENM, TORCH_ENF,
	    (keys_rd(keys.gpio, 0x300 + (TORCH_ENM / 8) * 0x10) >> ((TORCH_ENM % 8) * 4)) & 0xf,
	    (keys_rd(keys.gpio, 0x300 + (TORCH_ENF / 8) * 0x10) >> ((TORCH_ENF % 8) * 4)) & 0xf,
	    (keys_rd(keys.gpio, (TORCH_ENM / 32) * 0x10) >> (TORCH_ENM % 32)) & 1,
	    (keys_rd(keys.gpio, (TORCH_ENF / 32) * 0x10) >> (TORCH_ENF % 32)) & 1);
}

static LCK_GRP_DECLARE(torch_group, "lapis-torch");
static LCK_MTX_DECLARE(torch_lock, &torch_group);

static unsigned torch_said;

static void
torch_apply(void)
{
	bool on = torch_ready && torch_level > 0 && !torch_timed_out;
	if (on == torch_on_req) {
		return;
	}
	torch_pin(TORCH_ENF, false);
	torch_pin(TORCH_ENM, on);
	torch_on_req = on;
	torch_since = mach_absolute_time();
	if (torch_said++ < 40) {
		printf("LAPIS TORCH: %s (level %u; ENM dout %u din %u)\n", on ? "on" : "off", torch_level,
		    (keys_rd(keys.gpio, 0x100 + (TORCH_ENM / 32) * 0x10) >> (TORCH_ENM % 32)) & 1,
		    (keys_rd(keys.gpio, 0x200 + (TORCH_ENM / 32) * 0x10) >> (TORCH_ENM % 32)) & 1);
	}
}

/* the keys' thread, every 20 ms: the time limit */
static void
torch_tick(void)
{
	uint64_t ns;
	if (!torch_on_req) {
		return;
	}
	absolutetime_to_nanoseconds(mach_absolute_time() - torch_since, &ns);
	if (ns / NSEC_PER_SEC >= torch_max_s) {
		lck_mtx_lock(&torch_lock);
		torch_timed_out = true;
		torch_apply();
		lck_mtx_unlock(&torch_lock);
		printf("LAPIS TORCH: on for %u s: off until asked anew\n", torch_max_s);
	}
}

static int
torch_write(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	uint32_t level = 0;
	int error;
	if (uio_resid(uio) < (user_ssize_t)sizeof(level)) {
		return EINVAL;
	}
	error = uiomove((caddr_t)&level, sizeof(level), uio);
	if (error != 0) {
		return error;
	}
	lck_mtx_lock(&torch_lock);
	torch_level = level > 1000 ? 1000 : level;
	if (torch_level == 0) {
		torch_timed_out = false;
	}
	torch_apply();
	lck_mtx_unlock(&torch_lock);
	return 0;
}

static int
torch_read(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	uint32_t lit = torch_on_req ? torch_level : 0;
	if (uio_resid(uio) < (user_ssize_t)sizeof(lit)) {
		return EINVAL;
	}
	return uiomove((caddr_t)&lit, sizeof(lit), uio);
}

static int
torch_open(__unused dev_t dev, __unused int flags, __unused int type, __unused struct proc *p)
{
	return torch_ready ? 0 : ENXIO;
}

static int
torch_close(__unused dev_t dev, __unused int flags, __unused int type, __unused struct proc *p)
{
	return 0;
}

static const struct cdevsw torch_cdevsw = {
	.d_open = torch_open, .d_close = torch_close, .d_read = torch_read, .d_write = torch_write,
	.d_ioctl = eno_ioctl, .d_stop = eno_stop, .d_reset = eno_reset, .d_select = eno_select,
	.d_mmap = eno_mmap, .d_strategy = eno_strat, .d_type = 0
};

static void
torch_start(void)
{
	int major = cdevsw_add(-1, &torch_cdevsw);
	(void)PE_parse_boot_argn("lapistorch_max_s", &torch_max_s, sizeof(torch_max_s));
	if (major < 0 || devfs_make_node(makedev(major, 0), DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0666, "hakios-torch") == NULL) {
		printf("LAPIS TORCH: /dev/hakios-torch cannot be made\n");
		return;
	}
	torch_setup();
}

/*
 * The SCP (k138, boot-arg lapisscp=1): MediaTek's sensor co-processor, behind which Android's BMI260 (accelerometer,
 * gyroscope), QMC6308 (compass) and SIP1328 (light) are: no sensor is on the AP's own I2C. First, read only: is its
 * firmware in its SRAM (LK puts it there for Android), is it held in reset or running, where its DRAM is. Registers
 * from MediaTek's scp/rv (scp_reg.h, scp_helper.h): cfg 0x1cb24000, cfg_core0 0x1cb30000, cfg_core1 0x1cb40000, SRAM
 * (TCM) 0x1c400000 with struct scp_region_info_st at +4. Never the semaphores (cfg+0x18/0x1c).
 */
#define SCP_SRAM_PA	0x1c400000UL
#define SCP_CFG_PA	0x1cb24000UL
#define SCP_CORE0_PA	0x1cb30000UL
#define SCP_CORE1_PA	0x1cb40000UL

static void
scp_core_say(const char *name, vm_offset_t core)
{
	printf("LAPIS SCP: %s rstn_clr %08x rstn_set %08x status %08x pc %08x lr %08x sp %08x pc_latch %08x gr0 %08x gr1 %08x gr2 %08x gr3 %08x\n",
	    name, keys_rd(core, 0x00), keys_rd(core, 0x04), keys_rd(core, 0x70), keys_rd(core, 0x80), keys_rd(core, 0x84),
	    keys_rd(core, 0x88), keys_rd(core, 0xd0), keys_rd(core, 0x40), keys_rd(core, 0x44), keys_rd(core, 0x48),
	    keys_rd(core, 0x4c));
}

static void
scp_probe(void)
{
	vm_offset_t sram = ml_io_map(SCP_SRAM_PA, 0x1000), cfg = ml_io_map(SCP_CFG_PA, 0x1000);
	vm_offset_t c0 = ml_io_map(SCP_CORE0_PA, 0x1000), c1 = ml_io_map(SCP_CORE1_PA, 0x1000);
	static const char *const field[] = {
		"loader_start", "loader_size", "fw_start", "fw_size", "dram_start", "dram_size", "dram_backup",
		"struct_size", "log_thru_uart", "TaskContext", "scpctl", "regdump_start", "regdump_size", "params_start",
	};

	if (!sram || !cfg || !c0 || !c1) {
		printf("LAPIS SCP: map failed\n");
		return;
	}
	printf("LAPIS SCP: cfg+0 %08x +4 %08x +8 %08x +c %08x; gipc_in %08x\n", keys_rd(cfg, 0x0), keys_rd(cfg, 0x4),
	    keys_rd(cfg, 0x8), keys_rd(cfg, 0xc), keys_rd(cfg, 0x98));
	scp_core_say("core0", c0);
	scp_core_say("core1", c1);
	printf("LAPIS SCP: sram[0] %08x\n", keys_rd(sram, 0));
	for (unsigned i = 0; i < sizeof(field) / sizeof(field[0]); i++) {
		printf("LAPIS SCP: region %s %08x\n", field[i], keys_rd(sram, 4 + 4 * i));
	}
	printf("LAPIS SCP: sram 0x800.. %08x %08x %08x %08x\n", keys_rd(sram, 0x800), keys_rd(sram, 0x804),
	    keys_rd(sram, 0x808), keys_rd(sram, 0x80c));
	delay(200000);
	printf("LAPIS SCP: 200 ms later: core0 pc %08x status %08x, core1 pc %08x status %08x\n", keys_rd(c0, 0x80),
	    keys_rd(c0, 0x70), keys_rd(c1, 0x80), keys_rd(c1, 0x70));
}

/*
 * k139 (lapisscp=2): k138 found the SCP held in reset, nothing in its SRAM's code (0x800 on zero), and LK's region
 * table at SRAM+4: loader 0xb8000000 (8 KB), firmware 0xb8002000 (1 MB), its DRAM 0xb8700000 -- below XNU's RAM
 * (0x140000000 on), so left as LK left it. Android (secure-dump on) releases it through ATF:
 * MTK_SIP_TINYSYS_SCP_CONTROL (0xc2000528), MTK_TINYSYS_SCP_KERNEL_OP_RESET_RELEASE (3). Here the same, then 10 s
 * of watching: the cores' PC and status, the SRAM's code, and the five mailboxes' pending bits (their CLR register,
 * as MediaTek's mailbox driver reads it) and the first words of one that has any. Nothing is answered or cleared yet.
 */
static uint64_t
scp_smc(uint64_t op)
{
	register uint64_t x0 __asm__("x0") = 0xc2000528ULL;
	register uint64_t x1 __asm__("x1") = op;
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
scp_release_and_watch(void)
{
	static const uint64_t mbox_pa[5] = { 0x1cba0000UL, 0x1cbb0000UL, 0x1cbc0000UL, 0x1cbd0000UL, 0x1cbe0000UL };
	vm_offset_t sram = ml_io_map(SCP_SRAM_PA, 0x1000), c0 = ml_io_map(SCP_CORE0_PA, 0x1000), c1 = ml_io_map(SCP_CORE1_PA, 0x1000);
	vm_offset_t mbox[5];
	uint64_t r;

	for (int i = 0; i < 5; i++) {
		mbox[i] = ml_io_map(mbox_pa[i], 0x1000);
	}
	if (!sram || !c0 || !c1 || !mbox[0] || !mbox[4]) {
		printf("LAPIS SCP: map failed\n");
		return;
	}
	r = scp_smc(3);
	printf("LAPIS SCP: reset release through ATF: %llx; core0 rstn %08x/%08x\n", r, keys_rd(c0, 0x00), keys_rd(c0, 0x04));
	for (int t = 0; t < 40; t++) {
		uint32_t pend[5];

		delay(250000);
		for (int i = 0; i < 5; i++) {
			pend[i] = mbox[i] ? keys_rd(mbox[i], 0x10c) : 0;
		}
		printf("LAPIS SCP: %4d ms: core0 pc %08x st %08x core1 pc %08x st %08x code %08x mbox %x %x %x %x %x\n",
		    (t + 1) * 250, keys_rd(c0, 0x80), keys_rd(c0, 0x70), keys_rd(c1, 0x80), keys_rd(c1, 0x70),
		    keys_rd(sram, 0x800), pend[0], pend[1], pend[2], pend[3], pend[4]);
		for (int i = 0; i < 5; i++) {
			if (pend[i] != 0 && (t % 8) == 0) {
				printf("LAPIS SCP: mbox%d: %08x %08x %08x %08x %08x %08x %08x %08x\n", i, keys_rd(mbox[i], 0),
				    keys_rd(mbox[i], 4), keys_rd(mbox[i], 8), keys_rd(mbox[i], 12), keys_rd(mbox[i], 16),
				    keys_rd(mbox[i], 20), keys_rd(mbox[i], 24), keys_rd(mbox[i], 28));
			}
		}
	}
}

/*
 * k140 (lapisscp=3): k139: released, both cores run, and mailbox 1 at once holds bits 22 and 25. The pins, from
 * Android's DT (scp send-table / recv-table, #recv-cells-mode 1) laid out as MediaTek's mbox_setup_pin_table does
 * (is64d: each mailbox's send pins first, then its receive pins, sizes rounded up to 2 words, bit = 64-bit slot):
 * bit 25 = IPI 22 IPI_IN_SCP_READY_1 (1 word: its image size), bit 22 = IPI 21 IPI_IN_LOGGER_CTRL. A message is read
 * at the mailbox's base + slot * 4 and taken by writing its bit to CLR (+0x10c), then 1 to cfgreg_ap+0x18
 * (SCP2SPM IPC clear, scp_clr_spm_reg). On READY, Android's sensorhub (ready.c) sends IPI 31 IPI_OUT_SENSOR_NOTIFY,
 * struct sensor_comm_notify { seq, type 0, command 4 (SENS_COMM_NOTIFY_READY_CMD), length 0, crc8, value[5] } (7
 * words: mailbox 1 slot 26, bit 13, written then its bit to SET +0x100) and waits for the hub's own READY_CMD on IPI 32.
 * Here this runs in its own thread, so the keys don't wait.
 */
struct scp_pin {
	uint8_t id, mbox, size, slot, bit;
};

static const struct scp_pin scp_recv[] = {
	{ 1, 0, 2, 28, 14 }, { 2, 0, 26, 30, 15 }, { 36, 0, 1, 56, 28 }, { 15, 0, 1, 58, 29 },
	{ 20, 1, 10, 34, 17 }, { 21, 1, 6, 44, 22 }, { 22, 1, 1, 50, 25 }, { 30, 1, 2, 52, 26 }, { 32, 1, 7, 54, 27 },
	{ 5, 2, 1, 22, 11 }, { 8, 2, 10, 24, 12 }, { 34, 2, 16, 34, 17 }, { 51, 2, 10, 50, 25 },
	{ 7, 3, 2, 28, 14 }, { 38, 3, 1, 30, 15 }, { 28, 3, 5, 32, 16 }, { 27, 3, 2, 38, 19 }, { 35, 3, 4, 40, 20 },
	{ 40, 3, 4, 44, 22 }, { 44, 3, 4, 48, 24 },
};

static vm_offset_t scp_mbox[4], scp_ap;
static unsigned scp_said;
static bool scp_ready, scp_hub_ready;
static bool scp_acked, scp_list_got;
static uint8_t scp_ack[8], scp_seq;
static uint32_t scp_list_wp;
static void scp_data_read(uint32_t wp);

/* MediaTek's tiny_crc8 (the TINY_CRC8 nibble-table form) */
static uint8_t
scp_crc8(const uint8_t *p, unsigned n)
{
	static const uint8_t t[32] = {
		0x00, 0x5e, 0xbc, 0xe2, 0x61, 0x3f, 0xdd, 0x83, 0xc2, 0x9c, 0x7e, 0x20, 0xa3, 0xfd, 0x1f, 0x41,
		0x00, 0x9d, 0x23, 0xbe, 0x46, 0xdb, 0x65, 0xf8, 0x8c, 0x11, 0xaf, 0x32, 0xca, 0x57, 0xe9, 0x74,
	};
	uint8_t crc = 0;

	while (n-- > 0) {
		crc ^= *p++;
		crc = t[crc & 0xf] ^ t[16 + ((crc >> 4) & 0xf)];
	}
	return crc;
}

/* every message waiting in mailboxes 0-3: said (the first 60), taken */
static void
scp_take(void)
{
	for (int m = 0; m < 4; m++) {
		uint32_t pend = keys_rd(scp_mbox[m], 0x10c), known = 0;

		if (pend == 0) {
			continue;
		}
		for (unsigned i = 0; i < sizeof(scp_recv) / sizeof(scp_recv[0]); i++) {
			const struct scp_pin *p = &scp_recv[i];
			uint32_t w[16];
			unsigned n = p->size < 16 ? p->size : 16;

			if (p->mbox != m || (pend & (1u << p->bit)) == 0) {
				continue;
			}
			known |= 1u << p->bit;
			for (unsigned k = 0; k < n; k++) {
				w[k] = keys_rd(scp_mbox[m], 4u * (p->slot + k));
			}
			if (scp_said++ < 12) {
				printf("LAPIS SCP: in ipi %u (mbox%d bit %u, %u words):", p->id, m, p->bit, p->size);
				for (unsigned k = 0; k < n && k < 10; k++) {
					printf(" %08x", w[k]);
				}
				printf("\n");
			}
			if (p->id == 22 && !scp_ready) {
				scp_ready = true;
				printf("LAPIS SCP: READY (image size %x)\n", w[0]);
			}
			if (p->id == 32) {
				const uint8_t *b = (const uint8_t *)w;
				if (scp_said < 12 || (b[2] != 0 && b[2] != 1))
				printf("LAPIS SCP: hub notify seq %u type %u cmd %u len %u crc %02x (want %02x) value %d %d %d\n",
				    b[0], b[1], b[2], b[3], b[4], scp_crc8(b, 4), (int)w[2], (int)w[3], (int)w[4]);
				if (b[2] == 4) {
					scp_hub_ready = true;
				} else if (b[2] == 5) {
					scp_list_wp = w[2];
					scp_list_got = true;
				} else if (b[2] == 0 || b[2] == 1) {
					scp_data_read(w[2]);
				}
			}
			if (p->id == 30) {
				memcpy(scp_ack, w, 8);
				scp_acked = true;
			}
		}
		if ((pend & ~known) != 0 && scp_said++ < 200) {
			printf("LAPIS SCP: mbox%d unknown bits %08x\n", m, pend & ~known);
		}
		keys_wr(scp_mbox[m], 0x10c, pend);
		keys_wr(scp_ap, 0x18, 1);
	}
}

static void
scp_pump(unsigned ms, bool until_ready)
{
	for (unsigned t = 0; t < ms; t += 10) {
		scp_take();
		if (until_ready && scp_ready) {
			return;
		}
		delay(10000);
	}
}

/* WORDS words to a mailbox-1 send pin (SLOT, BIT), then its bit to SET; true once the SCP has taken it */
static bool
scp_send_pin(unsigned slot, unsigned bit, const uint32_t *w, unsigned words)
{
	if (keys_rd(scp_mbox[1], 0x100) & (1u << bit)) {
		printf("LAPIS SCP: pin bit %u busy: not sent\n", bit);
		return false;
	}
	for (unsigned k = 0; k < words; k++) {
		keys_wr(scp_mbox[1], 4u * (slot + k), w[k]);
	}
	__asm__ volatile("dsb sy" ::: "memory");
	keys_wr(scp_mbox[1], 0x100, 1u << bit);
	for (int t = 0; t < 100; t++) {
		if ((keys_rd(scp_mbox[1], 0x100) & (1u << bit)) == 0) {
			return true;
		}
		delay(1000);
	}
	printf("LAPIS SCP: pin bit %u not taken in 100 ms\n", bit);
	return false;
}

/* IPI 31 IPI_OUT_SENSOR_NOTIFY: struct sensor_comm_notify, 7 words, slot 26, bit 13 */
static bool
scp_notify(uint8_t cmd)
{
	uint32_t w[7] = { 0 };
	uint8_t *b = (uint8_t *)w;

	b[0] = scp_seq++;
	b[1] = 0;
	b[2] = cmd;
	b[3] = 0;
	b[4] = scp_crc8(b, 4);
	return scp_send_pin(26, 13, w, 7);
}

/*
 * IPI 29 IPI_OUT_SENSOR_CTRL (16 words, slot 10, bit 5): struct sensor_comm_ctrl { seq, type, command, length, crc8,
 * data at +8 }, answered on IPI 30 by struct sensor_comm_ack { seq, type, command, ret_val, crc8 }: its ret_val, or
 * -100 for no answer in 1 s
 */
static int
scp_ctrl(uint8_t type, uint8_t cmd, const void *data, uint8_t len)
{
	uint32_t w[16] = { 0 };
	uint8_t *b = (uint8_t *)w;
	unsigned words = (8u + len + 3) / 4;

	b[0] = scp_seq++;
	b[1] = type;
	b[2] = cmd;
	b[3] = len;
	b[4] = scp_crc8(b, 4);
	if (len) {
		memcpy(b + 8, data, len);
	}
	scp_acked = false;
	if (!scp_send_pin(10, 5, w, words)) {
		return -101;
	}
	for (int t = 0; t < 1000 && !scp_acked; t++) {
		scp_take();
		if (!scp_acked) {
			delay(1000);
		}
	}
	if (!scp_acked) {
		printf("LAPIS SCP: ctrl type %u cmd %u: no answer\n", type, cmd);
		return -100;
	}
	printf("LAPIS SCP: ctrl type %u cmd %u: ack seq %u type %u cmd %u ret %d crc %02x (want %02x)\n", type, cmd,
	    scp_ack[0], scp_ack[1], scp_ack[2], (int8_t)scp_ack[3], scp_ack[4], scp_crc8(scp_ack, 4));
	return (int8_t)scp_ack[3];
}

/*
 * k141: the shared memories. Android's scp-mem-tbl (id, size, alignment 0) laid out from mediatek,reserve-memory-scp_share
 * (0x8e000000, 0x11d0000; below XNU's RAM) as scp_reserve_memory_ioremap does: SENS_MEM_ID (2) 0x8eef2700 0x100000,
 * SENS_SUPER_MEM_ID (8) 0x8f196700 0x10000, SENS_LIST_MEM_ID (9) 0x8f1a6700 0x1000. Each starts with struct
 * share_mem_base { rp, wp, buffer_size, item_size, data at +16 } (share_mem_init); items: share_mem_data 36 bytes,
 * share_mem_super_data 76, share_mem_info 40. The SCP writes, we read and move rp.
 */
#define SHM_DATA_PA	0x8eef2700UL
#define SHM_SUPER_PA	0x8f196700UL
#define SHM_LIST_PA	0x8f1a6700UL
static vm_offset_t shm_data, shm_super, shm_list;
static unsigned scp_samples;
/* lapisscp=4: the samples for Darwin (imu.c's hw.sensors.*, through apply.py's seam) */
extern void lapis_imu_hub_start(void);
extern void lapis_imu_hub_sample(const int32_t a[3], const int32_t *gyro);
extern void lapis_imu_hub_mag(const int32_t m[3], int accuracy);
static bool scp_darwin;
static int32_t scp_gyro[3];
static uint64_t scp_gyro_at;
static unsigned scp_acc_n, scp_gyro_n, scp_mag_n, scp_uncal_n;

/*
 * k167: the ambient light sensor (the SCP's sip1328_als, type 5). Its latest reading for Darwin's light service
 * (device/xnu27-userland/hid_als.h): hw.sensors.lux (-1 before the first), hw.sensors.lux_number (counts them).
 * k168: the reading is in thousandths of a lux (17000..82000 where Android's display service said about 12 lux):
 * hw.sensors.lux is it over 1000, and the whole reading goes to the backlight's automatic curve (hakios_als_report,
 * bsd/dev/board/backlight.c), which Settings' Auto-Brightness switches on (hw.backlight.auto).
 */
extern void hakios_als_report(uint32_t millilux, const char *source);
SYSCTL_DECL(_hw_sensors);
static int32_t scp_lux = -1;
static uint32_t scp_als_n;
SYSCTL_INT(_hw_sensors, OID_AUTO, lux, CTLFLAG_RD | CTLFLAG_LOCKED, &scp_lux, 0, "the ambient light, lux (-1: none yet)");
SYSCTL_UINT(_hw_sensors, OID_AUTO, lux_number, CTLFLAG_RD | CTLFLAG_LOCKED, &scp_als_n, 0, "how many light readings so far");

static vm_offset_t
scp_shm_map(uint64_t pa, uint32_t size)
{
	vm_offset_t va = ml_io_map(pa & ~0xfffULL, size + (pa & 0xfff));

	return va ? va + (pa & 0xfff) : 0;
}

static void
scp_shm_init(vm_offset_t base, uint32_t size, uint32_t item)
{
	keys_wr(base, 0, 0);
	keys_wr(base, 4, 0);
	keys_wr(base, 12, item);
	keys_wr(base, 8, ((size - 16) / item) * item);
}

/* the data items from rp up to WP, said (the first 40), rp moved on */
static void
scp_data_read(uint32_t wp)
{
	uint32_t rp, size, item;

	if (!shm_data) {
		return;
	}
	rp = keys_rd(shm_data, 0);
	size = keys_rd(shm_data, 8);
	item = keys_rd(shm_data, 12);
	if (item != 36 || size == 0 || wp >= size || rp >= size) {
		printf("LAPIS SCP: data shm odd: rp %u wp %u size %u item %u\n", rp, wp, size, item);
		return;
	}
	while (rp != wp) {
		uint32_t w[9];

		for (int k = 0; k < 9; k++) {
			w[k] = keys_rd(shm_data, 16 + rp + 4 * k);
		}
		if (scp_samples++ < 20) {
			printf("LAPIS SCP: sample type %u action %u acc %u t %llu: %d %d %d %d %d %d\n", w[0] & 0xff,
			    (w[0] >> 8) & 0xff, (w[0] >> 16) & 0xff, (unsigned long long)w[1] | ((unsigned long long)w[2] << 32),
			    (int)w[3], (int)w[4], (int)w[5], (int)w[6], (int)w[7], (int)w[8]);
		}
		if (scp_darwin && (w[0] & 0xff) == 4 && ((w[0] >> 8) & 0xff) == 0) {           /* the gyroscope, micro-rad/s */
			for (int k = 0; k < 3; k++) {
				scp_gyro[k] = (int32_t)w[3 + k];
			}
			scp_gyro_at = mach_absolute_time();
			scp_gyro_n++;
		} else if (scp_darwin && (w[0] & 0xff) == 1 && ((w[0] >> 8) & 0xff) == 0) {    /* the accelerometer, mm/s^2 */
			int32_t a[3] = { (int32_t)w[3], (int32_t)w[4], (int32_t)w[5] };
			uint64_t ns = 0;

			if (scp_gyro_at) {
				absolutetime_to_nanoseconds(mach_absolute_time() - scp_gyro_at, &ns);
			}
			lapis_imu_hub_sample(a, scp_gyro_at && ns < 100000000ULL ? scp_gyro : NULL);
			scp_acc_n++;
		} else if (scp_darwin && (w[0] & 0xff) == 5 && ((w[0] >> 8) & 0xff) == 0) {    /* k167: ambient light, lux */
			if (scp_als_n < 5 || scp_als_n % 500 == 0) {
				printf("LAPIS SCP: light %d.%03d lux (then %d %d %d %d %d)\n", (int)w[3] / 1000, (int)w[3] % 1000, (int)w[4],
				    (int)w[5], (int)w[6], (int)w[7], (int)w[8]);
			}
			if ((int32_t)w[3] >= 0) {
				__atomic_store_n(&scp_lux, (int32_t)w[3] / 1000, __ATOMIC_SEQ_CST);
				hakios_als_report(w[3], "sip1328_als");
			}
			__atomic_add_fetch(&scp_als_n, 1, __ATOMIC_SEQ_CST);
		} else if (scp_darwin && (w[0] & 0xff) == 14 && ((w[0] >> 8) & 0xff) == 0) {   /* k165: uncalibrated, nT */
			int32_t m[3] = { (int32_t)w[3], (int32_t)w[4], (int32_t)w[5] };

			if (scp_uncal_n < 5 || scp_uncal_n % 3000 == 0) {
				printf("LAPIS SCP: uncalibrated magnetometer %d %d %d nT, accuracy %u (then %d %d %d)\n", m[0], m[1], m[2],
				    (w[0] >> 16) & 0xff, (int)w[6], (int)w[7], (int)w[8]);
			}
			lapis_imu_hub_mag(m, 0);
			scp_uncal_n++;
		} else if (scp_darwin && scp_uncal_n == 0 && (w[0] & 0xff) == 2 && ((w[0] >> 8) & 0xff) == 0) {    /* k150: the magnetometer, nT (k165: until the uncalibrated one comes) */
			int32_t m[3] = { (int32_t)w[3], (int32_t)w[4], (int32_t)w[5] };

			if (scp_mag_n < 5 || scp_mag_n % 3000 == 0) {
				printf("LAPIS SCP: magnetometer %d %d %d nT, accuracy %u (raw %d %d %d)\n", m[0], m[1], m[2],
				    (w[0] >> 16) & 0xff, (int)w[6], (int)w[7], (int)w[8]);
			}
			lapis_imu_hub_mag(m, (int)((w[0] >> 16) & 0xff));
			scp_mag_n++;
		}
		rp = (rp + item) % size;
	}
	keys_wr(shm_data, 0, rp);
}

static void scp_awake_again(void);
static int scp_level;

static void
scp_sensors(int level)
{
	/*
	 * Android's struct sensor_comm_share_mem is __packed: available_num at 0, then base_info[i] (8 bytes, aligned(4)
	 * inside but not in the packed struct) at 1 + 8 i: type at 1 + 8 i, base at 5 + 8 i; 36 bytes. k143 put them at
	 * 4 + 8 i and the SCP asserted (share_memory.c:537) on the garbage base.
	 */
	struct __attribute__((packed, aligned(4))) {
		uint8_t available_num;
		struct {
			uint8_t type;
			uint32_t base;
		} __attribute__((aligned(4))) info[4];
	} shm = { 0 };
	_Static_assert(sizeof(shm) == 36, "sensor_comm_share_mem is 36 bytes");
	_Static_assert(__builtin_offsetof(__typeof__(shm), info) == 1, "base_info at 1");
	struct {
		int64_t delay, latency;
	} batch = { 20000000LL, 0 };
	int r;

	shm_data = scp_shm_map(SHM_DATA_PA, 0x100000);
	shm_super = scp_shm_map(SHM_SUPER_PA, 0x10000);
	shm_list = scp_shm_map(SHM_LIST_PA, 0x1000);
	if (!shm_data || !shm_super || !shm_list) {
		printf("LAPIS SCP: shm map failed\n");
		return;
	}
	scp_shm_init(shm_data, 0x100000, 36);
	scp_shm_init(shm_super, 0x10000, 76);
	scp_shm_init(shm_list, 0x1000, 40);
	shm.available_num = 3;
	shm.info[0].type = 0;
	shm.info[0].base = (uint32_t)SHM_DATA_PA;
	shm.info[1].type = 1;
	shm.info[1].base = (uint32_t)SHM_SUPER_PA;
	shm.info[2].type = 2;
	shm.info[2].base = (uint32_t)SHM_LIST_PA;
	r = scp_ctrl(0, 11, &shm, sizeof(shm));         /* SENS_COMM_CTRL_SHARE_MEMORY_CMD */
	printf("LAPIS SCP: share memory config: %d\n", r);

	scp_list_got = false;
	scp_notify(5);                                  /* SENS_COMM_NOTIFY_LIST_CMD */
	for (int t = 0; t < 300 && !scp_list_got; t++) {
		scp_take();
		delay(1000);
	}
	if (!scp_list_got) {
		printf("LAPIS SCP: no sensor list\n");
	} else {
		uint32_t wp = scp_list_wp, rp = keys_rd(shm_list, 0), size = keys_rd(shm_list, 8);

		printf("LAPIS SCP: sensor list: wp %u (size %u item %u)\n", wp, size, keys_rd(shm_list, 12));
		for (int n = 0; n < 40 && rp != wp && size != 0 && wp < size; n++) {
			uint8_t e[40];

			for (int k = 0; k < 10; k++) {
				uint32_t v = keys_rd(shm_list, 16 + rp + 4 * k);
				memcpy(e + 4 * k, &v, 4);
			}
			e[23] = 0;
			e[39] = 0;
			printf("LAPIS SCP: sensor type %u gain %u name %s vendor %s\n", e[0],
			    e[4] | (e[5] << 8) | (e[6] << 16) | ((uint32_t)e[7] << 24), (const char *)e + 8, (const char *)e + 24);
			rp = (rp + 40) % size;
		}
		keys_wr(shm_list, 0, rp);
	}

	if (level >= 4) {
		/*
		 * k145: for Darwin, from here on: the accelerometer and the gyroscope at 50 Hz, each accelerometer sample to
		 * imu.c (with the gyroscope's latest rates), the mailboxes looked at every 10 ms; a line every 60 s.
		 */
		scp_darwin = true;
		lapis_imu_hub_start();
		r = scp_ctrl(1, 1, &batch, sizeof(batch));
		printf("LAPIS SCP: accelerometer enable: %d\n", r);
		r = scp_ctrl(4, 1, &batch, sizeof(batch));
		printf("LAPIS SCP: gyroscope enable: %d\n", r);
		r = scp_ctrl(2, 1, &batch, sizeof(batch));      /* k150: the magnetometer (qmc6308), 50 Hz */
		printf("LAPIS SCP: magnetometer enable: %d\n", r);
		/*
		 * k165: and its uncalibrated stream (type 14, uncali_mag): the calibrated one (type 2) is the field less the
		 * SCP's own estimate of the phone's offset, an estimate that comes and goes and drifts (k163-k164: raw ~450 uT
		 * one moment, ~43 uT the next, half-way in between later), which no offset kept by Darwin can follow. Darwin is
		 * given the uncalibrated samples only once they come (and works the offset out itself, hid_compass.h).
		 */
		r = scp_ctrl(14, 1, &batch, sizeof(batch));
		printf("LAPIS SCP: uncalibrated magnetometer enable: %d\n", r);
		r = scp_ctrl(5, 1, &batch, sizeof(batch));      /* k167: the ambient light sensor (sip1328_als) */
		printf("LAPIS SCP: light sensor enable: %d\n", r);
		for (unsigned t = 0, last_acc = 0;; t += 10) {
			scp_take();
			if (t % 60000 == 0 && t) {
				printf("LAPIS SCP: %u s: %u accelerometer, %u gyroscope, %u magnetometer samples\n", t / 1000, scp_acc_n,
				    scp_gyro_n, scp_mag_n);
			}
			if (t % 5000 == 0) {
				if (t && scp_acc_n == last_acc) {
					printf("LAPIS SCP: %u s: no accelerometer sample in 5 s; the awake lock again\n", t / 1000);
					scp_awake_again();
				}
				last_acc = scp_acc_n;
			}
			delay(10000);
		}
	}
	r = scp_ctrl(1, 1, &batch, sizeof(batch));      /* accelerometer, SENS_COMM_CTRL_ENABLE_CMD, 50 Hz */
	printf("LAPIS SCP: accelerometer enable: %d\n", r);
	for (int t = 0; t < 5000; t += 10) {
		scp_take();
		delay(10000);
	}
	printf("LAPIS SCP: %u samples in 5 s\n", scp_samples);
	r = scp_ctrl(1, 0, NULL, 0);                    /* SENS_COMM_CTRL_DISABLE_CMD */
	printf("LAPIS SCP: accelerometer disable: %d\n", r);
}

/*
 * k142: the SCP's own log. Its LOGGER_CTRL init message (IPI 21: 0x4c4f4701, struct SCP_LOG_INFO) gave dram_addr 0xf720c,
 * buf 0xf660c, start 0xf6608, end 0xf6604, maxlen 0xc00: a text ring in its SRAM (TCM at 0x1c400000). Read only.
 */
static void
scp_log_dump(const char *when)
{
	vm_offset_t t = ml_io_map(SCP_SRAM_PA + 0xf6000UL, 0x2000);
	char line[100];
	unsigned n = 0, lines = 0;

	if (!t) {
		return;
	}
	printf("LAPIS SCPLOG: %s: start %08x end %08x dram %08x\n", when, keys_rd(t, 0x608), keys_rd(t, 0x604), keys_rd(t, 0x120c));
	for (unsigned i = 0; i < 0xc00 && lines < 120; i += 4) {
		uint32_t v = keys_rd(t, 0x60c + i);

		for (int k = 0; k < 4; k++) {
			char c = (char)(v >> (8 * k));

			if (c == 0) {
				continue;
			}
			if (c == '\n' || n == sizeof(line) - 1) {
				line[n] = 0;
				if (n) {
					printf("LAPIS SCPLOG %03x: %s\n", i, line);
					lines++;
				}
				n = 0;
				if (c == '\n') {
					continue;
				}
			}
			line[n++] = (c >= 32 && c < 127) ? c : '.';
		}
	}
	if (n) {
		line[n] = 0;
		printf("LAPIS SCPLOG end: %s\n", line);
	}
}

/*
 * k143: is the SCP awake? Android's scp_awake_lock: 0xA0 | 1 << AP_AWAKE_LOCK (0) to INFRA_IRQ_SET (infracfg_ao
 * 0x10001000 + 0xb14); the SCP clears bit 0 once awake (Android polls 10 us x SCP_AWAKE_TIMEOUT); then the same to
 * INFRA_IRQ_CLEAR (+0xb18). The lock is kept (no unlock), so the SCP stays awake for the sensor commands.
 */
static void
scp_awake(const char *when, vm_offset_t c0, vm_offset_t c1)
{
	vm_offset_t ia = ml_io_map(0x10001000UL, 0x1000);
	uint32_t v = 0;
	int us;

	if (!ia) {
		return;
	}
	printf("LAPIS SCP: %s: pc core0", when);
	for (int k = 0; k < 4; k++) {
		printf(" %08x/%08x", keys_rd(c0, 0x80), keys_rd(c1, 0x80));
		delay(20000);
	}
	printf("; irq_set %08x\n", keys_rd(ia, 0xb14));
	keys_wr(ia, 0xb14, 0xA0 | 1);
	for (us = 0; us < 200000; us += 10) {
		v = keys_rd(ia, 0xb14);
		if ((v & 0xA0) != 0xA0 || (v & 1) == 0) {
			break;
		}
		delay(10);
	}
	keys_wr(ia, 0xb18, 0xA0 | 1);
	printf("LAPIS SCP: %s: awake lock %s after %d us (irq_set %08x); pc %08x/%08x\n", when,
	    (v & 0xA0) == 0xA0 && (v & 1) == 0 ? "taken" : "NOT taken", us, v, keys_rd(c0, 0x80), keys_rd(c1, 0x80));
}

static vm_offset_t scp_c0, scp_c1;

static void
scp_awake_again(void)
{
	scp_awake("again", scp_c0, scp_c1);
}

static void
scp_thread(void *arg, wait_result_t wr)
{
	static const uint64_t mbox_pa[4] = { 0x1cba0000UL, 0x1cbb0000UL, 0x1cbc0000UL, 0x1cbd0000UL };
	vm_offset_t c0 = ml_io_map(SCP_CORE0_PA, 0x1000), c1 = ml_io_map(SCP_CORE1_PA, 0x1000);
	uint64_t r;
	(void)arg; (void)wr;

	for (int i = 0; i < 4; i++) {
		scp_mbox[i] = ml_io_map(mbox_pa[i], 0x1000);
	}
	scp_ap = ml_io_map(0x1cb50000UL, 0x1000);
	if (!c0 || !c1 || !scp_ap || !scp_mbox[0] || !scp_mbox[1] || !scp_mbox[2] || !scp_mbox[3]) {
		printf("LAPIS SCP: map failed\n");
		return;
	}
	scp_c0 = c0;
	scp_c1 = c1;
	r = scp_smc(10);                               /* MTK_TINYSYS_SCP_KERNEL_OP_DRAM_REQ: keep its DRAM */
	printf("LAPIS SCP: DRAM request through ATF: %llx\n", r);
	r = scp_smc(3);
	printf("LAPIS SCP: reset release through ATF: %llx; core0 rstn %08x\n", r, keys_rd(c0, 0x00));
	scp_pump(3000, true);
	if (!scp_ready) {
		printf("LAPIS SCP: no READY in 3 s; core0 pc %08x core1 pc %08x\n", keys_rd(c0, 0x80), keys_rd(c1, 0x80));
		scp_pump(7000, false);
		return;
	}
	if (scp_notify(4)) {                           /* SENS_COMM_NOTIFY_READY_CMD */
		printf("LAPIS SCP: READY notify sent\n");
	}
	for (int s = 0; s < 10 && !scp_hub_ready; s++) {
		scp_pump(1000, false);
	}
	printf("LAPIS SCP: sensor hub %s; core0 pc %08x core1 pc %08x\n", scp_hub_ready ? "READY" : "did not say ready in 10 s",
	    keys_rd(c0, 0x80), keys_rd(c1, 0x80));
	scp_log_dump("after READY");
	scp_awake("after READY", c0, c1);
	if (scp_hub_ready) {
		scp_sensors(scp_level);
		scp_awake("after sensors", c0, c1);
		scp_log_dump("after sensors");
	}
	printf("LAPIS SCP: done (%u messages)\n", scp_said);
}

static void
keys_thread(void *arg, wait_result_t wr)
{
	static const char *const names[K_COUNT] = { "power", "volume-up", "volume-down" };
	static const uint32_t button[K_COUNT] = { HAKIOS_BUTTON_LOCK, HAKIOS_BUTTON_VOLUME_UP, HAKIOS_BUTTON_VOLUME_DOWN };
	uint8_t top = 0, id = 0;
	(void)arg; (void)wr;

	keys.gpio = ml_io_map(KEYS_GPIO_PA, 0x1000);
	keys.kpd = ml_io_map(KEYS_KPD_PA, 0x1000);
	keys.pmif = ml_io_map(KEYS_PMIF_PA, 0x1000);
	if (!keys.gpio || !keys.kpd || !keys.pmif) {
		printf("LAPIS KEYS: map failed\n");
		goto out;
	}
	/* Use only sources that read "released" now (nobody holds a key at boot). */
	keys.use_pmic = pmic_read(0x9, &id) && id == 0x63 &&
	    pmic_read(PMIC_TOPSTATUS, &top) &&
	    (top & (PMIC_PWRKEY | PMIC_HOMEKEY)) == (PMIC_PWRKEY | PMIC_HOMEKEY);
	keys.use_gpio = (keys_rd(keys.gpio, KEYS_GPIO_DI_32) & KEYS_VOLDN_GPIO) != 0;
	keys.use_kp = (keys_rd(keys.kpd, KEYS_KP_MEM1) & KEYS_VOLDN_KP) != 0;
	printf("LAPIS KEYS: pmic id=%02x top=%02x use pmic=%d gpio54=%d kp=%d\n",
	    id, top, keys.use_pmic, keys.use_gpio, keys.use_kp);
	{
		int want_torch = 0;
		(void)PE_parse_boot_argn("lapistorch", &want_torch, sizeof(want_torch));
		if (want_torch) {
			torch_start();
		}
	}
	{
		int want_scp = 0;
		(void)PE_parse_boot_argn("lapisscp", &want_scp, sizeof(want_scp));
		if (want_scp) {
			scp_probe();
		}
		if (want_scp == 2) {
			scp_release_and_watch();
		}
		if (want_scp >= 3) {
			thread_t st;
			scp_level = want_scp;
			if (kernel_thread_start(scp_thread, NULL, &st) == KERN_SUCCESS) {
				thread_deallocate(st);
			}
		}
	}

	for (;;) {
		bool now[K_COUNT];
		if (keys_sample(now)) {
			for (int k = 0; k < K_COUNT; k++) {
				if (now[k] != keys.down[k] && now[k] == keys.pending[k]) {
					keys.down[k] = now[k];
					hakios_touch_post(now[k] ? HAKIOS_BUTTON_DOWN : HAKIOS_BUTTON_UP, button[k], 0, 0);
					if (keys.logged < KEYS_LOG_LINES) {
						keys.logged++;
						printf("LAPIS KEYS: %s %s\n", names[k], now[k] ? "down" : "up");
					}
				}
				keys.pending[k] = now[k];
			}
		}
		torch_tick();
		keys_wait_ms(KEYS_PERIOD_MS);
	}
out:
	(void)thread_terminate(current_thread());
	thread_block(THREAD_CONTINUE_NULL);
}

void
hakios_lapis_keys_init(void)
{
	int enabled = 0;
	thread_t thread;
	if (keys.started) return;
	keys.started = true;
	(void)PE_parse_boot_argn("lapiskeys", &enabled, sizeof(enabled));
	if (!enabled) {
		return;
	}
	if (kernel_thread_start(keys_thread, NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
	} else {
		printf("LAPIS KEYS: thread start failed\n");
	}
}

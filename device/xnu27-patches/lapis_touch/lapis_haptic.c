/*
 * Lapis vibration motor for the hakios xnu-12377 kernel (iOS 27 track; device/xnu27-patches/apply.py 14).
 *
 * The motor: an Awinic AW86927 on I2C2 (0x11c22000) at 0x5a, as the iOS 16 driver drives it
 * (device/xnu-lapis/driver/sweet_lapis_haptic.c, proven from the shim by tools/lapis_shim/tvib.c v5): DATA_PORT takes
 * 8-bit stores on this bus; Android's idle registers cloned in; CONT play (PLAYCFG4 0x09 = 1 GO, = 2 STOP).
 *
 * What plays it: /dev/hakios-haptic, which hakios's audio HAL plug-in opens for its "Actuator" device and writes
 * Darwin's haptics to (mono 16-bit samples, 48 kHz: the system's feedbacks, vibrations, UIKit's taps). hakios's own
 * bsd/dev/board/haptic.c serves it with haptic=5 on its phone's pins; on lapis this one does. A write is only looked
 * at (its loudest sample and its length) and never waits -- the writer is the audio server's real-time thread; a
 * thread call starts the motor, and another stops it when the sound has been quiet for 15 ms. At most HP_MAX_MS of
 * play at a time, then as long a rest. Boot-arg lapishaptic=1 (a 60 ms buzz at the start shows the chip answers).
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <kern/clock.h>
#include <kern/locks.h>
#include <kern/thread_call.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>
#include <miscfs/devfs/devfs.h>
#include <sys/conf.h>
#include <sys/errno.h>
#include <sys/uio.h>
#include <sys/proc.h>

extern vm_offset_t ml_io_map(vm_offset_t, vm_size_t);

void hakios_lapis_haptic_init(void);
extern void HakiosHapticsReady(void);   /* iokit/Kernel/BoardHaptics.cpp: AHSFirmwareReadyNotifier */

/*
 * k84: iOS's haptic server (audiomxd's com.apple.audio.hapticd) starts only once an IOKit service of the class
 * AHSFirmwareReadyNotifier is registered (Apple's Taptic Engine driver publishes it); hakios's haptic.c does it as its
 * motor thread starts, this driver did not: every haptic of iOS went nowhere and the Actuator was never started.
 * Published from a thread call a little after the drivers start, when IOKit's platform is there.
 */
static void
hp_ready_fn(thread_call_param_t p0 __unused, thread_call_param_t p1 __unused)
{
	HakiosHapticsReady();
	printf("LAPIS HAPTIC: AHSFirmwareReadyNotifier published for iOS's haptic server\n");
}

#define HP_THRESHOLD        150         /* of 32768: quieter than this is silence (k88: was 600) */
#define HP_TAIL_MS          15          /* quiet this long after the last loud sample: stop */
#define HP_MIN_MS           50          /* k89: the shortest play: UIKit's taps are 10-15 ms, too short to be felt in CONT mode */
#define HP_TAP_DRV2         0x48        /* a play's first HP_SOFT_MS: k90's 0x7f and k91's 0x60 felt far too strong */
#define HP_SOFT_MS          80          /* k91: past this, a play drops to Android's drv2 (ringtones, long vibrations) */
#define HP_LONG_DRV2        0x2c        /* k92: below Android's 0x36: the user wants it gentler */
#define HP_MAX_MS           2000        /* the longest play at once; then as long a rest */

static LCK_GRP_DECLARE(hp_grp, "lapis-haptic");
static LCK_MTX_DECLARE(hp_lock, &hp_grp);
static thread_call_t hp_start_call, hp_stop_call;
static volatile uint64_t hp_until;      /* mach time: the loud sound written so far ends here */
static volatile bool hp_playing;
static bool hp_soft;                    /* k91: this play has dropped to HP_LONG_DRV2 */
static uint64_t hp_began, hp_rest_until;
static unsigned hp_plays, hp_capped;
static volatile uint64_t hp_asked;      /* lapis k86: when the first loud write of a play came (mach time) */
static unsigned hp_timed;

#define HP_I2C2_PA          0x11c22000UL
#define HP_ADDR             0x5au

#define HP_DATA_PORT        0x00
#define HP_INTR_MASK        0x08
#define HP_INTR_STAT        0x0c
#define HP_CONTROL          0x10
#define HP_TRANSFER_LEN     0x14
#define HP_TRANSAC_LEN      0x18
#define HP_START            0x24
#define HP_EXT_CONF         0x28
#define HP_FIFO_ADDR_CLR    0x38
#define HP_TRANSFER_LEN_AUX 0x44
#define HP_SLAVE_ADDR       0x94
#define HP_FIFO_STAT        0xf4
#define HP_CTL_RS           (1u << 1)
#define HP_CTL_DIR_CHANGE   (1u << 4)
#define HP_INT_COMP         (1u << 0)
#define HP_INT_ACKERR       (1u << 1)
#define HP_INT_HS_NACKERR   (1u << 2)
#define HP_INT_RS           (1u << 4)
#define HP_INT_ALL          (HP_INT_RS | HP_INT_HS_NACKERR | HP_INT_ACKERR | HP_INT_COMP)
#define HP_FS_START_CON     0x1800


/* AW86927 registers as Android's haptic_hv driver leaves them (idle),
 * device/captures/aw86927_android_regs_2026-11-22.txt */
static const uint8_t aw_android[][2] = {
	{ 0x06, 0xd7 },
	{ 0x07, 0x80 },
	{ 0x08, 0x00 },
	{ 0x0a, 0x08 },
	{ 0x0b, 0x00 },
	{ 0x0c, 0x00 },
	{ 0x0d, 0x00 },
	{ 0x0e, 0x00 },
	{ 0x0f, 0x00 },
	{ 0x10, 0x00 },
	{ 0x11, 0x00 },
	{ 0x12, 0x00 },
	{ 0x13, 0x00 },
	{ 0x14, 0x00 },
	{ 0x15, 0x00 },
	{ 0x16, 0x00 },
	{ 0x17, 0x00 },
	{ 0x18, 0x1e },
	{ 0x19, 0x8d },
	{ 0x1a, 0x6a },
	{ 0x1b, 0x06 },
	{ 0x1c, 0x58 },
	{ 0x1d, 0xff },
	{ 0x1e, 0x36 },
	{ 0x1f, 0x04 },
	{ 0x20, 0x06 },
	{ 0x21, 0x08 },
	{ 0x22, 0x0c },
	{ 0x23, 0x0c },
	{ 0x24, 0x62 },
	{ 0x25, 0x08 },
	{ 0x26, 0xa0 },
	{ 0x27, 0x08 },
	{ 0x28, 0x96 },
	{ 0x29, 0xe7 },
	{ 0x2a, 0x7f },
	{ 0x2b, 0x7f },
	{ 0x2c, 0x7f },
	{ 0x2d, 0x08 },
	{ 0x2e, 0x00 },
	{ 0x2f, 0x46 },
	{ 0x30, 0x00 },
	{ 0x31, 0x00 },
	{ 0x33, 0x81 },
	{ 0x34, 0x01 },
	{ 0x35, 0x01 },
	{ 0x36, 0x82 },
	{ 0x37, 0x02 },
	{ 0x38, 0x02 },
	{ 0x39, 0x44 },
	{ 0x3a, 0x40 },
	{ 0x3b, 0x05 },
	{ 0x3c, 0x08 },
	{ 0x3d, 0x00 },
	{ 0x3e, 0x1b },
	{ 0x43, 0x00 },
	{ 0x44, 0x00 },
	{ 0x45, 0x12 },
	{ 0x46, 0x09 },
	{ 0x47, 0x5a },
	{ 0x48, 0xa0 },
	{ 0x49, 0x28 },
	{ 0x4a, 0xbf },
	{ 0x4b, 0x32 },
	{ 0x4c, 0x00 },
	{ 0x4d, 0x24 },
	{ 0x4e, 0x04 },
};
/* written with TMCFG 0x5b = 0x7d (unlocked) */
static const uint8_t aw_android_trim[][2] = {
	{ 0x71, 0x93 },
	{ 0x72, 0x69 },
	{ 0x74, 0x89 },
	{ 0x75, 0x88 },
	{ 0x79, 0x09 },
};

static vm_offset_t hp_i2c;
static bool hp_ok;
static unsigned hp_errors;

static uint32_t
hp_rd(uint32_t off)
{
	uint32_t v = *(volatile uint16_t *)(hp_i2c + off);
	__asm__ volatile("dmb oshld" ::: "memory");
	return v;
}

static void
hp_wr(uint32_t off, uint32_t value)
{
	__asm__ volatile("dmb oshst" ::: "memory");
	*(volatile uint16_t *)(hp_i2c + off) = (uint16_t)value;
	__asm__ volatile("dsb osh" ::: "memory");
}

static void
hp_wr8(uint8_t value)
{
	__asm__ volatile("dmb oshst" ::: "memory");
	*(volatile uint8_t *)(hp_i2c + HP_DATA_PORT) = value;
	__asm__ volatile("dsb osh" ::: "memory");
}

static void
hp_setup(bool wrrd)
{
	uint32_t c = hp_rd(HP_CONTROL) & ~(HP_CTL_DIR_CHANGE | HP_CTL_RS);
	hp_wr(HP_CONTROL, wrrd ? (c | HP_CTL_DIR_CHANGE | HP_CTL_RS) : c);
	hp_wr(HP_EXT_CONF, HP_FS_START_CON);
	hp_wr(HP_SLAVE_ADDR, HP_ADDR << 1);
	hp_wr(HP_INTR_STAT, HP_INT_ALL);
	hp_wr(HP_FIFO_ADDR_CLR, 1);
	hp_wr(HP_INTR_MASK, HP_INT_ALL);
}

static bool
hp_go(void)
{
	uint32_t st = 0;
	hp_wr(HP_START, 1);
	for (unsigned i = 0; i < 20000; i++) {   /* ~20 ms */
		st = hp_rd(HP_INTR_STAT);
		if (st & (HP_INT_COMP | HP_INT_ACKERR | HP_INT_HS_NACKERR)) {
			break;
		}
		delay(1);
	}
	hp_wr(HP_INTR_STAT, HP_INT_ALL);
	if (!(st & HP_INT_COMP) || (st & (HP_INT_ACKERR | HP_INT_HS_NACKERR))) {
		hp_errors++;
		return false;
	}
	return true;
}

static int
hp_read(uint8_t reg)
{
	hp_setup(true);
	hp_wr(HP_TRANSFER_LEN, 1);
	hp_wr(HP_TRANSFER_LEN_AUX, 1);
	hp_wr(HP_TRANSAC_LEN, 2);
	hp_wr8(reg);
	if (!hp_go()) {
		return -1;
	}
	uint32_t count = hp_rd(HP_FIFO_STAT) & 0xfu;
	if (count == 2) {
		(void)hp_rd(HP_DATA_PORT);
	} else if (count != 1) {
		hp_errors++;
		return -1;
	}
	return (int)(hp_rd(HP_DATA_PORT) & 0xffu);
}

static bool
hp_write(uint8_t reg, uint8_t value)
{
	hp_setup(false);
	hp_wr(HP_TRANSFER_LEN_AUX, 0);
	hp_wr(HP_TRANSFER_LEN, 2);
	hp_wr(HP_TRANSAC_LEN, 1);
	hp_wr8(reg);
	hp_wr8(value);
	return hp_go();
}

static void
hp_bits(uint8_t reg, uint8_t mask, uint8_t value)
{
	int v = hp_read(reg);
	if (v >= 0) {
		(void)hp_write(reg, (uint8_t)((v & ~mask) | (value & mask)));
	}
}

static void
hp_go_locked(void)
{
	hp_bits(0x06, 0x80, 0x00);                      /* boost bypass */
	hp_bits(0x08, 0x03, 0x02);                      /* CONT */
	(void)hp_write(0x1d, 0xff);                     /* track on, drv1 0x7f */
	/*
	 * k90: Android's drv2 is 0x36 (~42%) after a drv1 kick of 0x04 half-cycles (~11 ms at 175 Hz): fine for its
	 * long vibrations, but UIKit's taps (10-15 ms, played 45 ms here) were not felt at all at that. Full strength
	 * for drv2 and a drv1 kick twice as long.
	 */
	(void)hp_write(0x1e, HP_TAP_DRV2);              /* drv2: k92 ~57% for taps, 0x2c after HP_SOFT_MS */
	(void)hp_write(0x1f, 0x06);                     /* drv1 time (Android 0x04) */
	(void)hp_write(0x20, 0xff);                     /* drv2 time: until stopped */
	(void)hp_write(0x09, 0x01);                     /* GO */
}

static void
hp_stop_fn(thread_call_param_t p0 __unused, thread_call_param_t p1 __unused)
{
	uint64_t now = mach_absolute_time(), until = hp_until, max_abs;

	nanoseconds_to_absolutetime((uint64_t)HP_MAX_MS * NSEC_PER_MSEC, &max_abs);
	lck_mtx_lock(&hp_lock);
	if (hp_playing && now < until && now - hp_began < max_abs) {
		uint64_t soft_abs;

		/* k91: a long play (a ringtone, a vibration) goes on at Android's strength */
		nanoseconds_to_absolutetime((uint64_t)HP_SOFT_MS * NSEC_PER_MSEC, &soft_abs);
		if (!hp_soft && now - hp_began >= soft_abs) {
			(void)hp_write(0x1e, HP_LONG_DRV2);
			hp_soft = true;
		} else if (!hp_soft) {
			if (until > hp_began + soft_abs) {
				until = hp_began + soft_abs;
			}
		}
		/* more came while it played: look again when that ends */
		lck_mtx_unlock(&hp_lock);
		(void)thread_call_enter_delayed(hp_stop_call, until);
		return;
	}
	if (hp_playing) {
		(void)hp_write(0x09, 0x02);             /* PLAYCFG4 STOP */
		hp_playing = false;
		if (now - hp_began >= max_abs) {
			hp_rest_until = now + max_abs;
			hp_capped++;
		}
	}
	lck_mtx_unlock(&hp_lock);
}

static void
hp_start_fn(thread_call_param_t p0 __unused, thread_call_param_t p1 __unused)
{
	uint64_t now = mach_absolute_time();

	lck_mtx_lock(&hp_lock);
	if (!hp_playing && now < hp_until && now >= hp_rest_until) {
		uint64_t asked = hp_asked, went, ns_wait = 0, ns_i2c = 0;

		hp_go_locked();
		went = mach_absolute_time();
		hp_playing = true;
		hp_soft = false;
		hp_began = now;
		hp_plays++;
		if (asked != 0) {
			absolutetime_to_nanoseconds(now - asked, &ns_wait);
		}
		absolutetime_to_nanoseconds(went - now, &ns_i2c);
		if (hp_timed++ < 120) {
			printf("LAPIS HAPTIC: play %u at %llu: written at %llu, %llu us to the thread call, %llu us of I2C to GO\n",
			    hp_plays, went, asked, ns_wait / 1000, ns_i2c / 1000);
		}
	}
	hp_asked = 0;
	lck_mtx_unlock(&hp_lock);
	(void)thread_call_enter_delayed(hp_stop_call, hp_until);
}

static int
hp_open(__unused dev_t dev, __unused int flags, __unused int type, __unused struct proc *p)
{
	static unsigned opens;
	char who[32];

	if (opens++ < 10) {
		proc_selfname(who, sizeof(who));
		printf("LAPIS HAPTIC: opened by %s (%u plays so far)\n", who, hp_plays);
	}
	return 0;
}

static int
hp_close(__unused dev_t dev, __unused int flags, __unused int type, __unused struct proc *p)
{
	return 0;
}

/* Darwin's haptic samples: the loud ones keep the motor going for as long as they last, and 15 ms more */
static int
hp_devwrite(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	int16_t samples[512];

	while (uio_resid(uio) >= 2) {
		user_ssize_t bytes = uio_resid(uio);
		uint32_t n, loud = 0;
		int error;

		if (bytes > (user_ssize_t)sizeof(samples)) {
			bytes = sizeof(samples);
		}
		bytes &= ~1;
		error = uiomove((caddr_t)samples, (int)bytes, uio);
		if (error) {
			return error;
		}
		n = (uint32_t)bytes / 2;
		for (uint32_t i = 0; i < n; i++) {
			int v = samples[i] < 0 ? -samples[i] : samples[i];
			if (v > HP_THRESHOLD) {
				loud = i + 1;
			}
		}
		{	/* k88: every burst of non-silent writes, when it ends: how many, how loud, when it began */
			static unsigned bursts, burst_writes;
			static int burst_peak;
			static uint64_t burst_began;
			int peak = 0;

			for (uint32_t i = 0; i < n; i++) {
				int v = samples[i] < 0 ? -samples[i] : samples[i];
				peak = v > peak ? v : peak;
			}
			if (peak > 0) {
				if (burst_writes++ == 0) {
					burst_began = mach_absolute_time();
				}
				burst_peak = peak > burst_peak ? peak : burst_peak;
			} else if (burst_writes != 0) {
				if (bursts++ < 300) {
					printf("LAPIS HAPTIC: burst at %llu: %u writes, peak %d%s (plays %u)\n", burst_began, burst_writes,
					    burst_peak, burst_peak > HP_THRESHOLD ? "" : ": UNDER THE THRESHOLD, not felt", hp_plays);
				}
				burst_writes = 0;
				burst_peak = 0;
			}
		}
		if (loud != 0 && hp_ok) {
			uint64_t until, extra;
			nanoseconds_to_absolutetime(((uint64_t)n * NSEC_PER_SEC / 48000) + HP_TAIL_MS * NSEC_PER_MSEC, &extra);
			until = mach_absolute_time() + extra;
			if (!hp_playing) {
				uint64_t min_abs;

				nanoseconds_to_absolutetime((uint64_t)HP_MIN_MS * NSEC_PER_MSEC, &min_abs);
				if (until < mach_absolute_time() + min_abs) {
					until = mach_absolute_time() + min_abs;
				}
			}
			if (until > hp_until) {
				hp_until = until;
			}
			if (!hp_playing) {
				if (hp_asked == 0) {
					hp_asked = mach_absolute_time();
				}
				(void)thread_call_enter(hp_start_call);
			}
		}
	}
	return 0;
}

static const struct cdevsw hp_cdevsw = {
	.d_open = hp_open, .d_close = hp_close, .d_read = eno_rdwrt, .d_write = hp_devwrite,
	.d_ioctl = eno_ioctl, .d_stop = eno_stop, .d_reset = eno_reset, .d_select = eno_select,
	.d_mmap = eno_mmap, .d_strategy = eno_strat, .d_type = 0
};

void
hakios_lapis_haptic_init(void)
{
	int enabled = 0, major;
	static bool started;

	if (started) {
		return;
	}
	started = true;
	if (!PE_parse_boot_argn("lapishaptic", &enabled, sizeof(enabled)) || enabled == 0) {
		return;
	}
	hp_i2c = ml_io_map(HP_I2C2_PA, 0x1000);
	hp_start_call = thread_call_allocate_with_priority(hp_start_fn, NULL, THREAD_CALL_PRIORITY_HIGH);
	hp_stop_call = thread_call_allocate_with_priority(hp_stop_fn, NULL, THREAD_CALL_PRIORITY_HIGH);
	if (!hp_i2c || !hp_start_call || !hp_stop_call) {
		printf("LAPIS HAPTIC: setup failed\n");
		return;
	}
	int hi = hp_read(0x57), lo = hp_read(0x58);
	if (hi != 0x92 || lo != 0x70) {
		printf("LAPIS HAPTIC: no AW86927 (id %d/%d, errors %u)\n", hi, lo, hp_errors);
		return;
	}
	unsigned bad = 0;
	for (unsigned i = 0; i < sizeof(aw_android) / sizeof(aw_android[0]); i++) {
		(void)hp_write(aw_android[i][0], aw_android[i][1]);
	}
	(void)hp_write(0x5b, 0x7d);                     /* TMCFG unlock */
	for (unsigned i = 0; i < sizeof(aw_android_trim) / sizeof(aw_android_trim[0]); i++) {
		(void)hp_write(aw_android_trim[i][0], aw_android_trim[i][1]);
	}
	(void)hp_write(0x5b, 0x00);                     /* TMCFG lock */
	for (unsigned i = 0; i < sizeof(aw_android) / sizeof(aw_android[0]); i++) {
		if (hp_read(aw_android[i][0]) != aw_android[i][1]) {
			bad++;
		}
	}
	hp_ok = true;
	major = cdevsw_add(-1, &hp_cdevsw);
	if (major < 0 || devfs_make_node(makedev(major, 0), DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0666, "hakios-haptic") == NULL) {
		printf("LAPIS HAPTIC: cannot create /dev/hakios-haptic\n");
		hp_ok = false;
		return;
	}
	printf("LAPIS HAPTIC: AW86927 ready (%u read-only/differing regs, i2c errors %u): /dev/hakios-haptic\n", bad, hp_errors);
	{
		static thread_call_t ready_call;
		uint64_t deadline;

		ready_call = thread_call_allocate(hp_ready_fn, NULL);
		clock_interval_to_deadline(2, NSEC_PER_SEC, &deadline);
		if (ready_call != NULL) {
			(void)thread_call_enter_delayed(ready_call, deadline);
		}
	}
	/* a buzz at the start: the chip answers and the motor turns. k275: off unless lapishaptic_buzz=1 (the user
	 * found it annoying) */
	int buzz = 0;
	(void)PE_parse_boot_argn("lapishaptic_buzz", &buzz, sizeof(buzz));
	if (buzz) {
		uint64_t extra;
		nanoseconds_to_absolutetime(60 * NSEC_PER_MSEC, &extra);
		hp_until = mach_absolute_time() + extra;
		(void)thread_call_enter(hp_start_call);
	}
}

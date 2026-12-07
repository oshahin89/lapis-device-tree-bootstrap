/*
 * Lapis speakers for the hakios xnu-12377 kernel (iOS 27 track; device/xnu27-patches/apply.py 12): a sink of
 * /dev/hakios-audio (sys/board/audio.h), which hakios's HAL plug-in (HakiosAudio.driver in the audio server) writes
 * Darwin's mixed sound to. The path is the iOS 16 driver's (device/xnu-lapis/driver/sweet_lapis_audio.c, proven
 * on the phone; recipe in device/lapis_audio_bringup.md): AFE memif DL0 (a ring in AFE SRAM) -> I2S OUT4 -> two
 * NXP TFA9865 amps on I2C6 (0x34, 0x37), APLL2 and the AFE set as Android sets them for playback.
 *
 * The sink (the writer's real-time thread, must not wait) puts frames into a lock-free queue (one writer, one
 * reader); a thread waits for frames, starts the speaker, feeds the ring behind the DMA's read pointer every 5 ms,
 * and stops the speaker after a second with nothing to play. Level: a fixed ceiling (iOS 16's: 4000 of 32768)
 * and Darwin's volume (hakios_audio_volume(): 6 dB a halving). Boot-arg lapissound=1.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <kern/sched_prim.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>
#include <sys/board/audio.h>

extern vm_offset_t ml_io_map(vm_offset_t, vm_size_t);
extern kern_return_t thread_terminate(thread_t);

void hakios_lapis_sound_init(void);

#define AU_GPIO_PA          0x10005000UL
#define AU_TOPCK_PA         0x10000000UL
#define AU_APMIX_PA         0x1000c000UL
#define AU_AFE_PA           0x11050000UL
#define AU_AFE_SIZE         0x9000
#define AU_RING_PA          0x11060000UL   /* AFE SRAM, unused by Android's streams */
#define AU_RING_BYTES       (48u * 4u * 42u)
#define AU_I2C6_PA          0x11e01000UL

#define AU_DATA_PORT        0x00
#define AU_INTR_MASK        0x08
#define AU_INTR_STAT        0x0c
#define AU_CONTROL          0x10
#define AU_TRANSFER_LEN     0x14
#define AU_TRANSAC_LEN      0x18
#define AU_START            0x24
#define AU_EXT_CONF         0x28
#define AU_FIFO_ADDR_CLR    0x38
#define AU_TRANSFER_LEN_AUX 0x44
#define AU_SLAVE_ADDR       0x94
#define AU_FIFO_STAT        0xf4
#define AU_CTL_RS           (1u << 1)
#define AU_CTL_DIR_CHANGE   (1u << 4)
#define AU_CTL_ACKERR_DET   (1u << 5)
#define AU_INT_COMP         (1u << 0)
#define AU_INT_ACKERR       (1u << 1)
#define AU_INT_HS_NACKERR   (1u << 2)
#define AU_INT_RS           (1u << 4)
#define AU_INT_ALL          (AU_INT_RS | AU_INT_HS_NACKERR | AU_INT_ACKERR | AU_INT_COMP)
#define AU_FS_START_CON     0x1800

static vm_offset_t au_gpio, au_topck, au_apmix, au_afe, au_ring, au_i2c, au_scp;
static unsigned au_errors;
static int au_sleep_chan;

/* frames from the sink to the feeder: one writer (the sink), one reader (the feeder) */
#define AU_QUEUE_FRAMES     16384u      /* a third of a second */
#define AU_CEILING          12000       /* of 32768 (iOS 16's 4000 was hardly heard on iOS 27, k27); lapissound_ceiling=N */
static uint32_t au_ceiling = AU_CEILING;
static const int16_t au_tone[48] = {
	0, 783, 1553, 2296, 3000, 3653, 4243, 4760, 5196, 5543, 5796, 5949, 6000, 5949, 5796, 5543, 5196, 4760, 4243, 3653,
	3000, 2296, 1553, 783, 0, -783, -1553, -2296, -3000, -3653, -4243, -4760, -5196, -5543, -5796, -5949, -6000, -5949,
	-5796, -5543, -5196, -4760, -4243, -3653, -3000, -2296, -1553, -783
};
static uint32_t au_queue[AU_QUEUE_FRAMES];
static volatile uint32_t au_queue_head, au_queue_tail;  /* written by the sink / by the feeder */
static uint64_t au_accepted, au_dropped;
/* how the HAL writes (k35: its timed waits wake on time, yet it keeps up at 0.69): per write, its frames and the time
 * since the one before, while one stretch of sound lasts; said with the feeder's counts */
static uint64_t au_w_last, au_w_calls, au_w_gap_sum, au_w_gap_max, au_w_gap_min = ~0ULL, au_w_long;
static uint32_t au_w_min = ~0u, au_w_max, au_w_sizes[4], au_w_size_n[4];
static volatile int au_mic_busy;       /* the microphone probe runs: the speakers wait (k121) */
static volatile int au_clocks_done;    /* APLL2 and the audio clocks set */

static uint32_t
lapis_sink(const int16_t *frames, uint32_t count)
{
	uint32_t head = au_queue_head, tail = __atomic_load_n(&au_queue_tail, __ATOMIC_ACQUIRE);
	uint64_t now = mach_absolute_time();

	if (au_w_last != 0) {
		uint64_t gap = now - au_w_last;
		au_w_gap_sum += gap;
		au_w_gap_max = gap > au_w_gap_max ? gap : au_w_gap_max;
		au_w_gap_min = gap < au_w_gap_min ? gap : au_w_gap_min;
		au_w_long += gap > 390000ULL;     /* over 30 ms (13 MHz) */
	}
	au_w_last = now;
	au_w_calls++;
	au_w_min = count < au_w_min ? count : au_w_min;
	au_w_max = count > au_w_max ? count : au_w_max;
	for (unsigned k = 0; k < 4; k++) {
		if (au_w_size_n[k] == 0 || au_w_sizes[k] == count) {
			au_w_sizes[k] = count;
			au_w_size_n[k]++;
			break;
		}
	}
	uint32_t room = AU_QUEUE_FRAMES - (head - tail), n = count < room ? count : room;

	for (uint32_t i = 0; i < n; i++) {
		int l = frames[i * 2] * (int)au_ceiling / 32768, r = frames[i * 2 + 1] * (int)au_ceiling / 32768;

		au_queue[(head + i) % AU_QUEUE_FRAMES] = (uint16_t)l | ((uint32_t)(uint16_t)r << 16);
	}
	__atomic_store_n(&au_queue_head, head + n, __ATOMIC_RELEASE);
	au_accepted += n;
	au_dropped += count - n;
	return n;
}

static uint32_t
au_queue_count(void)
{
	return __atomic_load_n(&au_queue_head, __ATOMIC_ACQUIRE) - au_queue_tail;
}

/* up to `count' frames, silence after the queue's end; how many were real */
static uint32_t
au_queue_pop(uint32_t *frames, uint32_t count)
{
	uint32_t tail = au_queue_tail, have = __atomic_load_n(&au_queue_head, __ATOMIC_ACQUIRE) - tail;
	uint32_t n = count < have ? count : have;

	for (uint32_t i = 0; i < n; i++) {
		frames[i] = au_queue[(tail + i) % AU_QUEUE_FRAMES];
	}
	for (uint32_t i = n; i < count; i++) {
		frames[i] = 0;
	}
	__atomic_store_n(&au_queue_tail, tail + n, __ATOMIC_RELEASE);
	return n;
}

static uint32_t
au_rd(vm_offset_t base, uint32_t off)
{
	uint32_t v = *(volatile uint32_t *)(base + off);
	__asm__ volatile("dmb oshld" ::: "memory");
	return v;
}

static void
au_wr(vm_offset_t base, uint32_t off, uint32_t value)
{
	__asm__ volatile("dmb oshst" ::: "memory");
	*(volatile uint32_t *)(base + off) = value;
	__asm__ volatile("dsb osh" ::: "memory");
}

static uint32_t
au_i2r(uint32_t off)
{
	uint32_t v = *(volatile uint16_t *)(au_i2c + off);
	__asm__ volatile("dmb oshld" ::: "memory");
	return v;
}

static void
au_i2w(uint32_t off, uint32_t value)
{
	__asm__ volatile("dmb oshst" ::: "memory");
	*(volatile uint16_t *)(au_i2c + off) = (uint16_t)value;
	__asm__ volatile("dsb osh" ::: "memory");
}

static void
au_i2w8(uint8_t value)
{
	__asm__ volatile("dmb oshst" ::: "memory");
	*(volatile uint8_t *)(au_i2c + AU_DATA_PORT) = value;
	__asm__ volatile("dsb osh" ::: "memory");
}

static void
au_i2c_setup(uint32_t addr7, bool wrrd)
{
	uint32_t c = (au_i2r(AU_CONTROL) & ~(AU_CTL_DIR_CHANGE | AU_CTL_RS)) | AU_CTL_ACKERR_DET;
	au_i2w(AU_CONTROL, wrrd ? (c | AU_CTL_DIR_CHANGE | AU_CTL_RS) : c);
	au_i2w(AU_EXT_CONF, AU_FS_START_CON);
	au_i2w(AU_SLAVE_ADDR, addr7 << 1);
	au_i2w(AU_INTR_STAT, AU_INT_ALL);
	au_i2w(AU_FIFO_ADDR_CLR, 1);
	au_i2w(AU_INTR_MASK, AU_INT_ALL);
}

static bool
au_i2c_go(void)
{
	uint32_t st = 0;
	au_i2w(AU_START, 1);
	for (unsigned i = 0; i < 20000; i++) {
		st = au_i2r(AU_INTR_STAT);
		if (st & (AU_INT_COMP | AU_INT_ACKERR | AU_INT_HS_NACKERR)) {
			break;
		}
		delay(1);
	}
	au_i2w(AU_INTR_STAT, AU_INT_ALL);
	if (!(st & AU_INT_COMP) || (st & (AU_INT_ACKERR | AU_INT_HS_NACKERR))) {
		au_errors++;
		return false;
	}
	return true;
}

static int
tfa_read(uint32_t addr7, uint8_t reg)
{
	au_i2c_setup(addr7, true);
	au_i2w(AU_TRANSFER_LEN, 1);
	au_i2w(AU_TRANSFER_LEN_AUX, 2);
	au_i2w(AU_TRANSAC_LEN, 2);
	au_i2w8(reg);
	if (!au_i2c_go()) {
		return -1;
	}
	uint32_t count = au_i2r(AU_FIFO_STAT) & 0xfu;
	if (count == 3) {
		(void)au_i2r(AU_DATA_PORT);
	} else if (count != 2) {
		au_errors++;
		return -1;
	}
	uint32_t hi = au_i2r(AU_DATA_PORT) & 0xffu, lo = au_i2r(AU_DATA_PORT) & 0xffu;
	return (int)(hi << 8 | lo);
}

static bool
tfa_write(uint32_t addr7, uint8_t reg, uint16_t value)
{
	au_i2c_setup(addr7, false);
	au_i2w(AU_TRANSFER_LEN_AUX, 0);
	au_i2w(AU_TRANSFER_LEN, 3);
	au_i2w(AU_TRANSAC_LEN, 1);
	au_i2w8(reg);
	au_i2w8((uint8_t)(value >> 8));
	au_i2w8((uint8_t)value);
	return au_i2c_go();
}

static void
tfa_both(uint8_t reg, uint16_t value)
{
	(void)tfa_write(0x37, reg, value);
	(void)tfa_write(0x34, reg, value);
}

static void
au_pin_mode(unsigned pin, uint32_t mode)
{
	uint32_t off = 0x300 + (pin / 8) * 0x10, sh = (pin % 8) * 4;
	au_wr(au_gpio, off, (au_rd(au_gpio, off) & ~(0xfu << sh)) | (mode << sh));
}

static void
au_pin_high(unsigned pin)
{
	uint32_t bit = 1u << (pin % 32), bank = (pin / 32) * 0x10;
	au_pin_mode(pin, 0);
	au_wr(au_gpio, 0x100 + bank, au_rd(au_gpio, 0x100 + bank) | bit);
	au_wr(au_gpio, bank, au_rd(au_gpio, bank) | bit);
}

static void
au_sleep_ms(unsigned ms)
{
	uint64_t deadline;
	clock_interval_to_deadline(ms, NSEC_PER_MSEC, &deadline);
	(void)assert_wait_deadline(&au_sleep_chan, THREAD_UNINT, deadline);
	thread_block(THREAD_CONTINUE_NULL);
}

/* APLL2 as mtk_pll_prepare: CON3 PWR_ON, ISO off, CON0 EN, tuner enable; the audio clock selects */
static void
au_clocks_on(void)
{
	au_wr(au_apmix, 0x358, au_rd(au_apmix, 0x358) | 1u);
	delay(1);
	au_wr(au_apmix, 0x358, au_rd(au_apmix, 0x358) & ~2u);
	delay(1);
	au_wr(au_apmix, 0x34c, au_rd(au_apmix, 0x34c) | 1u);
	au_wr(au_apmix, 0x00c, au_rd(au_apmix, 0x00c) | 2u);
	delay(30);
	au_wr(au_topck, 0x320, 0x23ffd);
	au_clocks_done = 1;
}

/* Feed the ring behind the DMA read head (a 512-byte guard) until a second of nothing to play. False on a fault. */
static bool
au_stream_pump(void)
{
	uint32_t cur = au_rd(au_afe, 0x444c);
	if (cur < AU_RING_PA || cur >= AU_RING_PA + AU_RING_BYTES) {
		printf("LAPIS SOUND: invalid initial DL0 pointer %#x\n", cur);
		return false;
	}
	uint32_t safe = (((cur - AU_RING_PA) & ~3u) + AU_RING_BYTES - 512u) % AU_RING_BYTES;
	uint64_t last = mach_absolute_time(), underruns = 0, played = 0;
	unsigned idle_ticks = 0;
	bool ok = true;
	for (;;) {
		au_sleep_ms(5);
		uint64_t now = mach_absolute_time(), elapsed_ns = 0;
		absolutetime_to_nanoseconds(now - last, &elapsed_ns);
		last = now;
		if (elapsed_ns > 25000000ULL) {
			printf("LAPIS SOUND: feeder late (%llu ns), stopping\n", (unsigned long long)elapsed_ns);
			ok = false;
			break;
		}
		cur = au_rd(au_afe, 0x444c);
		if (cur < AU_RING_PA || cur >= AU_RING_PA + AU_RING_BYTES) {
			printf("LAPIS SOUND: invalid DL0 pointer %#x, stopping\n", cur);
			ok = false;
			break;
		}
		uint32_t next = (((cur - AU_RING_PA) & ~3u) + AU_RING_BYTES - 512u) % AU_RING_BYTES;
		uint32_t bytes = (next + AU_RING_BYTES - safe) % AU_RING_BYTES;
		if (bytes > 5120u) {
			printf("LAPIS SOUND: pointer advanced too far, stopping\n");
			ok = false;
			break;
		}
		uint32_t below = 0, generation = 0;
		bool muted = false;
		if (!hakios_audio_volume(&below, &muted, &generation)) {
			below = 0;
			muted = false;
		}
		unsigned shift = below / 48;    /* eighths of a dB: 6 dB a halving */
		if (shift > 15) shift = 15;
		unsigned got_tick = 0;
		while (bytes) {
			uint32_t frames[256];
			unsigned count = bytes / 4;
			if (count > 256) count = 256;
			unsigned got = au_queue_pop(frames, count);
			for (unsigned i = 0; i < count; i++) {
				int l = (int16_t)(frames[i] & 0xffff), r = (int16_t)(frames[i] >> 16);
				if (muted) l = r = 0;
				else { l /= (1 << shift); r /= (1 << shift); }
				frames[i] = (uint16_t)l | ((uint32_t)(uint16_t)r << 16);
			}
			played += got;
			got_tick += got;
			underruns += count - got;
			for (unsigned i = 0; i < count; i++) {
				*(volatile uint32_t *)(au_ring + safe) = frames[i];
				safe = (safe + 4) % AU_RING_BYTES;
			}
			__asm__ volatile("dsb oshst" ::: "memory");
			bytes -= count * 4;
		}
		idle_ticks = got_tick ? 0 : idle_ticks + 1;
		if (idle_ticks >= 200) {
			break;
		}
	}
	printf("LAPIS SOUND: accepted %llu dropped %llu fed %llu silent %llu frames\n",
	    (unsigned long long)au_accepted, (unsigned long long)au_dropped,
	    (unsigned long long)played, (unsigned long long)underruns);
	{
		uint64_t avg = au_w_calls > 1 ? au_w_gap_sum / (au_w_calls - 1) : 0, a_ns = 0, mn_ns = 0, mx_ns = 0;
		absolutetime_to_nanoseconds(avg, &a_ns);
		absolutetime_to_nanoseconds(au_w_gap_min == ~0ULL ? 0 : au_w_gap_min, &mn_ns);
		absolutetime_to_nanoseconds(au_w_gap_max, &mx_ns);
		printf("LAPIS SOUND: HAL writes: %llu, %u..%u frames (%u x%u, %u x%u, %u x%u, %u x%u), every %llu us on average "
		    "(%llu..%llu us), %llu gaps over 30 ms\n", au_w_calls, au_w_min == ~0u ? 0 : au_w_min, au_w_max,
		    au_w_sizes[0], au_w_size_n[0], au_w_sizes[1], au_w_size_n[1], au_w_sizes[2], au_w_size_n[2], au_w_sizes[3],
		    au_w_size_n[3], a_ns / 1000, mn_ns / 1000, mx_ns / 1000, au_w_long);
		au_w_last = au_w_calls = au_w_gap_sum = au_w_gap_max = au_w_long = 0;
		au_w_gap_min = ~0ULL;
		au_w_min = ~0u;
		au_w_max = 0;
		for (unsigned k = 0; k < 4; k++) {
			au_w_sizes[k] = au_w_size_n[k] = 0;
		}
	}
	return ok;
}

static void
au_thread(void *arg __unused, wait_result_t wr __unused)
{
	unsigned plays = 0;

	au_gpio = ml_io_map(AU_GPIO_PA, 0x1000);
	au_topck = ml_io_map(AU_TOPCK_PA, 0x1000);
	au_apmix = ml_io_map(AU_APMIX_PA, 0x1000);
	au_afe = ml_io_map(AU_AFE_PA, AU_AFE_SIZE);
	au_ring = ml_io_map(AU_RING_PA, 0x2000);
	au_i2c = ml_io_map(AU_I2C6_PA, 0x1000);
	au_scp = ml_io_map(0x1c001000UL, 0x1000);
	if (!au_gpio || !au_topck || !au_apmix || !au_afe || !au_ring || !au_i2c || !au_scp) {
		printf("LAPIS SOUND: map failed\n");
		goto out;
	}
	/* the first start comes at once, not on Darwin's first sound: the chime then tells whether the speakers' path works
	 * before anything of Darwin's is involved (lapissound_chime=0: wait for Darwin as later starts do) */
	int boot_chime = 1;
	(void)PE_parse_boot_argn("lapissound_chime", &boot_chime, sizeof(boot_chime));
	const int want_chime = boot_chime;	/* (0: no chime at all, at boot or at Darwin's first sound) */
	for (;;) {
		while (!boot_chime && au_queue_count() == 0) {
			au_sleep_ms(20);
		}
		boot_chime = 0;
		while (au_mic_busy) {
			au_sleep_ms(20);
		}
		/* the audio power domain is on after a reboot from Android (PWR_CON 0x1c001e18 = 0xc200000d) */
		uint32_t pwr = au_rd(au_scp, 0xe18);
		if ((pwr & 0xc0000000u) != 0xc0000000u) {
			printf("LAPIS SOUND: audio domain off (PWR_CON %#x): no sound this run\n", pwr);
			hakios_audio_set_sink("none", NULL);
			goto out;
		}
		au_clocks_on();

		/* AFE clocks, top control, I2S OUT4 / IN4 (Android's playback values) */
		for (uint32_t o = 0; o <= 0x10; o += 4) {
			au_wr(au_afe, o, 0);
		}
		au_wr(au_afe, 0x14, 9);
		au_wr(au_afe, 0x38, 0x375);
		au_wr(au_afe, 0x1204, 0xb8);
		au_wr(au_afe, 0x13c4, 0x80098465);
		au_wr(au_afe, 0x13c8, 0x0410c462);
		au_wr(au_afe, 0x13cc, 0x15f80000);
		au_wr(au_afe, 0x13d0, 0x00a00100);
		au_wr(au_afe, 0x13e4, 0x1800);
		au_wr(au_afe, 0x13c0, 0x109ff802);
		au_wr(au_afe, 0x1590, 0x0a000445);
		au_wr(au_afe, 0x1580, 0x109ff800);
		au_wr(au_afe, 0x1690, 0x88b2a008);
		for (unsigned pin = 42; pin <= 45; pin++) {
			au_pin_mode(pin, 2);
		}


		/* ring of silence, memif DL0, DL0 -> I2S OUT4 */
		for (uint32_t i = 0; i < AU_RING_BYTES / 4; i++) {
			*(volatile uint32_t *)(au_ring + i * 4) = 0;
		}
		au_wr(au_afe, 0x4440, 0);
		au_wr(au_afe, 0x4450, 0);
		au_wr(au_afe, 0x4444, (uint32_t)AU_RING_PA);
		au_wr(au_afe, 0x4454, (uint32_t)AU_RING_PA + AU_RING_BYTES - 1);
		au_wr(au_afe, 0x4460, 0xau << 8);              /* 48 kHz, stereo, 16 bit */
		au_wr(au_afe, 0x2f04, au_rd(au_afe, 0x2f04) | 1u);
		au_wr(au_afe, 0x2f24, au_rd(au_afe, 0x2f24) | 2u);

		/* amps: out of reset, 0x01 bit 2, Android's start */
		au_pin_high(188);
		au_pin_high(189);
		delay(5000);
		int rev = tfa_read(0x34, 0x03);
		if (rev != 0x9866) {
			printf("LAPIS SOUND: no TFA9865 at 6-0034 (rev %#x, i2c errors %u): no sound this run\n", rev, au_errors);
			hakios_audio_set_sink("none", NULL);
			goto out;
		}
		for (uint32_t a = 0x34; a <= 0x37; a += 3) {
			int r1 = tfa_read(a, 0x01);
			if (r1 >= 0) {
				(void)tfa_write(a, 0x01, (uint16_t)(r1 | 0x04));
			}
		}
		tfa_both(0x00, 0xf250);
		au_wr(au_afe, 0x13c0, 0x109ff803);
		au_wr(au_afe, 0x1580, 0x109ff801);
		au_wr(au_afe, 0x4460, au_rd(au_afe, 0x4460) | (1u << 28));
		delay(2000);
		tfa_both(0x00, 0xf258);
		tfa_both(0x00, 0xf250);
		tfa_both(0xe0, 1);
		tfa_both(0xe1, 1);
		tfa_both(0x00, 0xf258);
		if (plays++ < 3) {
			printf("LAPIS SOUND: speakers on, amp 0x34: 0x10 %#x 0x12 %#x 0x13 %#x, i2c errors %u\n",
			    (unsigned)tfa_read(0x34, 0x10), (unsigned)tfa_read(0x34, 0x12), (unsigned)tfa_read(0x34, 0x13), au_errors);
		}
		if (plays == 1) {
			/* the first time: a second of the iOS 16 chime (1 kHz) straight into the ring, to hear the path itself */
			uint32_t cur = au_rd(au_afe, 0x444c);
			for (unsigned t = 0; want_chime && t < 200; t++) {	/* a second */
				for (uint32_t i = 0; i < AU_RING_BYTES / 4; i++) {
					uint16_t v = (uint16_t)au_tone[i % 48];
					*(volatile uint32_t *)(au_ring + i * 4) = (uint32_t)v << 16 | v;
				}
				au_sleep_ms(5);
			}
			for (uint32_t i = 0; i < AU_RING_BYTES / 4; i++) {
				*(volatile uint32_t *)(au_ring + i * 4) = 0;
			}
			printf("LAPIS SOUND: chime, DL0 %#x -> %#x\n", cur, au_rd(au_afe, 0x444c));
			{
				/* how fast DL0 really takes frames, by this kernel's clock: its read pointer every ~1 ms for
				 * ~200 ms, the forward steps added up (the ring is 2016 frames, ~42 ms at 48 kHz) */
				uint64_t f0 = 0, t0 = mach_absolute_time(), t1, ns = 0, frq;
				uint32_t last = au_rd(au_afe, 0x444c), now_p;
				for (unsigned k = 0; k < 200; k++) {
					delay(1000);
					now_p = au_rd(au_afe, 0x444c);
					f0 += ((now_p + AU_RING_BYTES - last) % AU_RING_BYTES) / 4;
					last = now_p;
				}
				t1 = mach_absolute_time();
				absolutetime_to_nanoseconds(t1 - t0, &ns);
				__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(frq));
				printf("LAPIS SOUND: DL0 took %llu frames in %llu us of this kernel's time: %llu frames a second "
				    "(CNTFRQ_EL0 %llu Hz)\n", f0, ns / 1000, ns ? f0 * 1000000000ULL / ns : 0, frq);
			}
		}
		bool ok = au_stream_pump();
		tfa_both(0x00, 0xf250);
		au_wr(au_afe, 0x4460, au_rd(au_afe, 0x4460) & ~(1u << 28));
		au_wr(au_afe, 0x13c0, 0x109ff802);
		au_wr(au_afe, 0x1580, 0x109ff800);
		if (!ok) {
			printf("LAPIS SOUND: stopped after a fault: no more sound this run\n");
			hakios_audio_set_sink("none", NULL);
			goto out;
		}
	}
out:
	(void)thread_terminate(current_thread());
	thread_block(THREAD_CONTINUE_NULL);
}

/* MT6369 (SID 5) while Android records (device/captures/lapis_mic_android_rec_2026-12-07/codec_2.txt), monitors left out */
static const struct { uint16_t reg; uint8_t value; } au_mic_android[] = {
	{ 0x00b6, 0xc2 }, { 0x00b9, 0x00 }, { 0x0191, 0x42 }, { 0x042b, 0x09 }, { 0x2301, 0xc8 }, { 0x2303, 0x10 },
	{ 0x2308, 0x0c }, { 0x2309, 0x1a }, { 0x230a, 0x22 }, { 0x230b, 0x01 }, { 0x230c, 0x60 }, { 0x230f, 0x20 },
	{ 0x2316, 0x01 }, { 0x231d, 0x06 }, { 0x2381, 0xc9 }, { 0x2383, 0x10 }, { 0x2388, 0x01 }, { 0x238b, 0x01 },
	{ 0x238f, 0x40 }, { 0x2392, 0xa0 }, { 0x2393, 0xcb }, { 0x239c, 0x01 }, { 0x23a2, 0x21 }, { 0x23a3, 0xd8 },
	{ 0x23af, 0x01 }, { 0x23bc, 0x10 }, { 0x23bd, 0x02 }, { 0x23be, 0x30 }, { 0x23bf, 0x07 }, { 0x23c0, 0x30 },
	{ 0x23c1, 0x43 }, { 0x23c2, 0x03 }, { 0x23c4, 0x30 }, { 0x23c5, 0x63 }, { 0x23c6, 0x63 }, { 0x23c7, 0x63 },
	{ 0x23c8, 0x40 }, { 0x23ca, 0x01 }, { 0x23cb, 0x10 }, { 0x23cc, 0x10 }, { 0x23cd, 0x02 }, { 0x23ce, 0x7f },
	{ 0x23cf, 0x10 }, { 0x23d0, 0x02 }, { 0x23d1, 0x02 }, { 0x23d3, 0x13 }, { 0x23db, 0xa2 }, { 0x23dc, 0x01 },
	{ 0x23dd, 0x68 }, { 0x23de, 0x01 }, { 0x23df, 0x1e }, { 0x2401, 0xcd }, { 0x2403, 0x10 }, { 0x2404, 0x01 },
	{ 0x2408, 0x72 }, { 0x2409, 0xf8 }, { 0x240b, 0x80 }, { 0x240c, 0xc0 }, { 0x240d, 0x80 }, { 0x240e, 0x40 },
	{ 0x2410, 0x51 }, { 0x2411, 0x02 }, { 0x2412, 0x01 }, { 0x2413, 0x4a }, { 0x241c, 0x04 }, { 0x241d, 0x11 },
	{ 0x241e, 0x91 }, { 0x241f, 0x23 }, { 0x2420, 0xa3 }, { 0x2421, 0x68 }, { 0x2422, 0xa7 }, { 0x2423, 0x79 },
	{ 0x2424, 0xa8 }, { 0x2425, 0x01 }, { 0x2428, 0x01 }, { 0x242d, 0xfc }, { 0x2432, 0x12 }, { 0x2433, 0x60 },
	{ 0x243a, 0x09 }, { 0x2442, 0x09 }, { 0x244a, 0x55 }, { 0x244c, 0x55 }, { 0x2481, 0xcd }, { 0x2483, 0x10 },
	{ 0x2484, 0x05 }, { 0x2489, 0xb0 }, { 0x248a, 0x15 }, { 0x248b, 0x15 }, { 0x248d, 0x01 }, { 0x248e, 0x01 },
	{ 0x248f, 0x2c }, { 0x2490, 0x01 }, { 0x2491, 0x03 }, { 0x2500, 0x08 }, { 0x2508, 0x41 }, { 0x2509, 0xd1 },
	{ 0x250a, 0xc1 }, { 0x250b, 0x51 }, { 0x250c, 0x00 }, { 0x250d, 0x00 }, { 0x250e, 0x00 }, { 0x2511, 0x08 },
	{ 0x2512, 0x15 }, { 0x2513, 0x15 }, { 0x2514, 0x01 }, { 0x2517, 0x04 }, { 0x2519, 0x21 }, { 0x251b, 0x74 },
	{ 0x251d, 0x07 }, { 0x251f, 0x20 }, { 0x2520, 0x10 }, { 0x2521, 0x04 }, { 0x2527, 0x03 }, { 0x2528, 0x18 },
	{ 0x2529, 0x12 }, { 0x252a, 0x13 }, { 0x252b, 0x00 }, { 0x252c, 0x31 }, { 0x252d, 0x00 }, { 0x252e, 0x80 },
	{ 0x252f, 0x01 }, { 0x2530, 0x23 },
};

/*
 * ---- the microphone, a probe (k121; boot-arg lapismic=1) ----
 *
 * The iOS 16 probe (device/xnu-lapis/driver/lapis_mic_hw_probe.h, v6..v9) set the AFE and the MT6369 codec as
 * Android's capture and saw nothing reach VUL9 from the codec; the codec's MTKAIF monitors read zero. 2026-12-07, on
 * Android during a real recording (device/lapis_mic_bringup.md): the AFE is exactly as that probe sets it, 0x23b0..bb
 * read zero on Android too, and the signs of a live codec are 0x23d4..d6 / 0x23da. And the codec changes registers the
 * probe never wrote: 0x00b6 0x02->0xc2, 0x00b9 0xc0->0x00, 0x0191 0x63->0x42, 0x042b 0x04->0x09, 0x240b/0x240c,
 * 0x2432/0x2433/0x243a.
 *
 * Once, ~45 s after boot, while the speakers are idle (they wait for it): the iOS 16 probe's set-up ("old"), measured;
 * then the new registers added ("new"), measured again; then every codec register that differs from Android's
 * recording said; everything put back. Measured: VUL9's cursor, how many ring words the DMA wrote and how they change
 * and their peak, and the codec monitors. No sound is kept or said.
 */
#define AU_MIC_RING_PA      0x11059000u    /* AFE SRAM, VUL9's ring (Android's capture buffer) */
#define AU_MIC_RING_SIZE    0x4000u
#define AU_MIC_ON           (1u << 28)
#define AU_MIC_MARK         0xac51e379u
#define AU_PMIF_PA          0x1cc04000UL
#define AU_PMIF_SW          (0x800u + 0x40u * 2u)   /* SWINF channel 2, lapis_keys.c's */

extern lck_mtx_t lapis_pmif_lock;
extern void lapis_log_flush_now(void);
static vm_offset_t au_pmif;
static volatile int au_mic_busy;       /* the speakers wait while the probe runs */
static volatile int au_clocks_done;    /* APLL2 and the audio clocks set (by the speakers or the probe) */

static bool
au_pmif_wait(uint32_t fsm)
{
	for (unsigned i = 0; i < 2000; i++) {
		if (((au_rd(au_pmif, AU_PMIF_SW + 0x28) >> 1) & 7u) == fsm) {
			return true;
		}
		delay(1);
	}
	return false;
}

/* one PMIC byte; -1 when the channel does not answer */
static int
au_pmic_rd(uint32_t sid, uint32_t addr)
{
	int v = -1;
	lck_mtx_lock(&lapis_pmif_lock);
	if (au_pmif_wait(0)) {
		au_wr(au_pmif, AU_PMIF_SW + 0x00, (3u << 30) | (sid << 24) | (addr & 0xffffu));
		if (au_pmif_wait(6)) {
			v = (int)(au_rd(au_pmif, AU_PMIF_SW + 0x14) & 0xffu);
			au_wr(au_pmif, AU_PMIF_SW + 0x24, 1);
		}
	}
	lck_mtx_unlock(&lapis_pmif_lock);
	return v;
}

static bool
au_pmic_wr(uint32_t sid, uint32_t addr, uint8_t value)
{
	bool ok = false;
	lck_mtx_lock(&lapis_pmif_lock);
	if (au_pmif_wait(0)) {
		au_wr(au_pmif, AU_PMIF_SW + 0x04, value);
		au_wr(au_pmif, AU_PMIF_SW + 0x00, (3u << 30) | (1u << 29) | (sid << 24) | (addr & 0xffffu));
		ok = au_pmif_wait(0);
	}
	lck_mtx_unlock(&lapis_pmif_lock);
	return ok;
}

/* what was changed, put back in reverse */
static struct { uint8_t sid; uint16_t reg; uint8_t old; } au_mic_undo[256];
static unsigned au_mic_undone, au_mic_faults;

static bool
au_mic_set(uint32_t sid, uint16_t reg, uint8_t mask, uint8_t value)
{
	int old = au_pmic_rd(sid, reg);
	if (old < 0 || au_mic_undone >= sizeof(au_mic_undo) / sizeof(au_mic_undo[0])) {
		printf("LAPIS MIC: %u:%#x not read\n", sid, reg);
		au_mic_faults++;
		return false;
	}
	au_mic_undo[au_mic_undone].sid = (uint8_t)sid;
	au_mic_undo[au_mic_undone].reg = reg;
	au_mic_undo[au_mic_undone].old = (uint8_t)old;
	au_mic_undone++;
	if (!au_pmic_wr(sid, reg, (uint8_t)((old & ~mask) | (value & mask)))) {
		printf("LAPIS MIC: %u:%#x not written\n", sid, reg);
		au_mic_faults++;
		return false;
	}
	return true;
}

static void
au_mic_monitors(const char *phase)
{
	static const uint16_t mons[] = { 0x23b2, 0x23b6, 0x23d4, 0x23d5, 0x23d6, 0x23da, 0x2436, 0x2437, 0x243e, 0x243f };
	for (unsigned pass = 0; pass < 3; pass++) {
		printf("LAPIS MIC: %s codec monitors %u:", phase, pass);
		for (unsigned i = 0; i < sizeof(mons) / sizeof(mons[0]); i++) {
			printf(" %x=%x", mons[i], au_pmic_rd(5, mons[i]) & 0x1ff);
		}
		printf("\n");
		au_sleep_ms(30);
	}
}

/* two seconds of VUL9: the cursor's moves, the words the DMA wrote (not our mark), their changes and peak */
static bool
au_mic_measure(volatile uint32_t *ring, const char *phase)
{
	unsigned moves = 0, written = 0, changes[2] = {0, 0}, nonzero[2] = {0, 0}, peak[2] = {0, 0};
	uint32_t last_cursor = au_rd(au_afe, 0x4f1c), previous[2] = {0, 0};

	for (uint32_t i = 0; i < AU_MIC_RING_SIZE / 4; i++) {
		ring[i] = AU_MIC_MARK;
	}
	__asm__ volatile("dsb sy" ::: "memory");
	for (unsigned tick = 0; tick < 20; tick++) {
		au_sleep_ms(100);
		uint32_t cursor = au_rd(au_afe, 0x4f1c);
		moves += cursor != last_cursor;
		last_cursor = cursor;
	}
	for (uint32_t i = 0; i < AU_MIC_RING_SIZE / 4; i++) {
		uint32_t raw = ring[i], u = raw & 0xffffffu, ch = i & 1u;
		unsigned mag = (u & 0x800000u) ? 0x1000000u - u : u;
		if (raw == AU_MIC_MARK) {
			continue;
		}
		written++;
		changes[ch] += raw != previous[ch];
		previous[ch] = raw;
		nonzero[ch] += mag != 0;
		if (mag > peak[ch]) {
			peak[ch] = mag;
		}
	}
	printf("LAPIS MIC: %s VUL9 cursor %#x moved %u/20, words written %u of %u, changes %u/%u, nonzero %u/%u, "
	    "peak24 %u/%u\n", phase, last_cursor, moves, written, AU_MIC_RING_SIZE / 4, changes[0], changes[1],
	    nonzero[0], nonzero[1], peak[0], peak[1]);
	printf("LAPIS MIC: %s AFE 4f10 %#x 4f14 %#x 4f1c %#x 4f24 %#x 4f30 %#x 2500 %#x 2520 %#x bd0 %#x 1190 %#x 1208 %#x"
	    " 0 %#x 4 %#x 14 %#x\n", phase, au_rd(au_afe, 0x4f10), au_rd(au_afe, 0x4f14), au_rd(au_afe, 0x4f1c),
	    au_rd(au_afe, 0x4f24), au_rd(au_afe, 0x4f30), au_rd(au_afe, 0x2500), au_rd(au_afe, 0x2520), au_rd(au_afe, 0x0bd0),
	    au_rd(au_afe, 0x1190), au_rd(au_afe, 0x1208), au_rd(au_afe, 0x0), au_rd(au_afe, 0x4), au_rd(au_afe, 0x14));
	au_mic_monitors(phase);
	lapis_log_flush_now();
	return changes[0] > 8 || changes[1] > 8;
}

static void
au_mic_compare(void)
{
	unsigned differ = 0, failed = 0;
	for (unsigned i = 0; i < sizeof(au_mic_android) / sizeof(au_mic_android[0]); i++) {
		int v = au_pmic_rd(5, au_mic_android[i].reg);
		if (v < 0) {
			failed++;
		} else if (v != au_mic_android[i].value && ++differ <= 60) {
			printf("LAPIS MIC: codec %#x ios %#x android %#x\n", au_mic_android[i].reg, v, au_mic_android[i].value);
		}
	}
	printf("LAPIS MIC: codec %u of %u registers differ from Android's recording (%u not read)\n", differ,
	    (unsigned)(sizeof(au_mic_android) / sizeof(au_mic_android[0])), failed);
}

/* the AFE while Android records (device/xnu-lapis/driver/lapis_mic_reference.h; equal to 2026-12-07's capture), but
 * UL0 (0x0bd0) and the MTKAIF receiver (0x1190, 0x11f0, 0x1204), which the probe turns on in Android's order */
static const struct { uint16_t reg; uint32_t value; } au_mic_afe_android[] = {
	{ 0x0000, 0x00000000 }, { 0x0004, 0x00000000 }, { 0x0008, 0x00000000 }, { 0x000c, 0x00000000 },
	{ 0x0010, 0x00000000 }, { 0x0014, 0x00000003 }, { 0x0020, 0x00000000 }, { 0x0024, 0x000000ff },
	{ 0x0028, 0x00000000 }, { 0x002c, 0x00000000 }, { 0x0b80, 0x000001f0 }, { 0x0b84, 0x00000000 },
	{ 0x0b88, 0x00000000 }, { 0x0b8c, 0x00000000 }, { 0x0b98, 0x00000000 }, { 0x0b9c, 0x00000000 },
	{ 0x0ba0, 0x80070404 }, { 0x0bac, 0x00000000 }, { 0x0bb0, 0x00070a85 }, { 0x0bbc, 0x00000000 },
	{ 0x0bc0, 0x00000000 }, { 0x0bc4, 0x00000000 }, { 0x0bc8, 0x00000000 }, { 0x0bcc, 0x00000000 },
	{ 0x0bd4, 0x7fff0412 }, { 0x0bd8, 0x00000000 }, { 0x0bec, 0x00000000 }, { 0x0bf0, 0x00003fb8 },
	{ 0x0bf4, 0x3fb80000 }, { 0x0bf8, 0x3fb80000 }, { 0x0bfc, 0x0000c048 }, { 0x0c00, 0x004b0044 },
	{ 0x0c04, 0xff80ffcc }, { 0x0c08, 0x00c6000d }, { 0x0c0c, 0xfeef0049 }, { 0x0c10, 0x0125ff0d },
	{ 0x0c14, 0xff3a01ef }, { 0x0c18, 0xffa3fcdb }, { 0x0c1c, 0x026e0439 }, { 0x0c20, 0xfa84fb4d },
	{ 0x0c24, 0x094203df }, { 0x0c28, 0xf2c1ff03 }, { 0x0c2c, 0x1068fafb }, { 0x0c30, 0xef5f0fd7 },
	{ 0x0c34, 0x04d8dba9 }, { 0x0c38, 0x7fff55fe }, { 0x0c3c, 0x7fff55fe }, { 0x0c40, 0x00000000 },
	{ 0x0c44, 0x00000000 }, { 0x0c48, 0x00000000 }, { 0x0c50, 0x00000000 }, { 0x0c54, 0x7fff0412 },
	{ 0x0c58, 0x00000000 }, { 0x0c5c, 0x00000000 }, { 0x1194, 0x00707063 }, { 0x1198, 0x00000730 },
	{ 0x119c, 0x00034330 }, { 0x11a0, 0x06300000 }, { 0x11a4, 0x00000000 }, { 0x11a8, 0x00000000 },
	{ 0x11ac, 0x00000000 }, { 0x11b0, 0x00000000 }, { 0x11b4, 0x00000000 }, { 0x11b8, 0x00000000 },
	{ 0x11bc, 0x00000000 }, { 0x11c0, 0x00000000 }, { 0x11c4, 0x00000000 }, { 0x11c8, 0x00000000 },
	{ 0x11cc, 0x00000000 }, { 0x11d0, 0x00000000 }, { 0x11d4, 0x00000000 }, { 0x11d8, 0x00000000 },
	{ 0x11dc, 0x00000000 }, { 0x11e0, 0x00000000 }, { 0x11e4, 0x00000000 }, { 0x11e8, 0x00000000 },
	{ 0x11ec, 0x00000000 }, { 0x11f4, 0x00707063 }, { 0x11f8, 0x00000730 }, { 0x11fc, 0x00034330 },
	{ 0x1200, 0x06303100 }, { 0x1280, 0x000000b0 }, { 0x1284, 0x000010b0 }, { 0x1288, 0x00000092 },
	{ 0x128c, 0x00e58336 }, { 0x1290, 0x000000b0 }, { 0x1294, 0x00e58336 }, { 0x1298, 0xf872f872 },
	{ 0x129c, 0xf872f872 }, { 0x2500, 0x00010000 }, { 0x2520, 0x00020000 },
};
static uint32_t au_mic_afe_saved[sizeof(au_mic_afe_android) / sizeof(au_mic_afe_android[0])];

static void
au_mic_probe(void)
{
	/* the iOS 16 probe's AFE set-up (values from Android's capture, AFE side checked equal 2026-12-07) */
	static const uint32_t offsets[] = {
		0x04, 0x14, 0x1204, 0x1190, 0x11f0,
		0x1194, 0x1198, 0x119c, 0x11a0, 0x11f4, 0x11f8, 0x11fc, 0x1200,
		0x0bd4, 0x0bec, 0x0bf0, 0x0bf4, 0x0bf8, 0x0bfc, 0x0bd0,
		0x2500, 0x2520, 0x4f10, 0x4f14, 0x4f20, 0x4f24,
	};
	static const uint32_t values[] = {
		0, 3, 0xb8, 0x00010000, 0x00010000,
		0x00707063, 0x730, 0x34330, 0x06300000, 0x00707063, 0x730, 0x34330, 0x06303100,
		0x7fff0412, 0, 0x3fb8, 0x3fb80000, 0x3fb80000, 0xc048, 0x60400,
		1u << 16, 1u << 17, 0, AU_MIC_RING_PA, 0, AU_MIC_RING_PA + AU_MIC_RING_SIZE - 1,
	};
	static const struct { uint16_t reg; uint8_t mask, value; } codec[] = {
		{ 0x00d0, 0x3f, 0x09 }, { 0x25a0, 0x30, 0x20 }, { 0x2514, 0x01, 0x01 },
		{ 0x25a2, 0x01, 0x01 }, { 0x25a2, 0x04, 0x04 }, { 0x25a2, 0x20, 0x20 },
		{ 0x230c, 0x06, 0 }, { 0x2519, 0x71, 0x21 },
		{ 0x238f, 0xc0, 0x40 }, { 0x2388, 0x01, 0x01 },
		{ 0x23de, 0x07, 0x01 }, { 0x23db, 0x3f, 0x22 },
		{ 0x2508, 0xc1, 0x41 }, { 0x250a, 0xc1, 0xc1 },
		{ 0x2509, 0xd7, 0xd1 }, { 0x250b, 0x77, 0x51 },
		{ 0x23d0, 0x7f, 0x02 }, { 0x23d1, 0x7f, 0x02 },
		{ 0x23bc, 0xff, 0x10 }, { 0x23bd, 0xff, 0x02 },
		{ 0x23d3, 0xff, 0x12 }, { 0x23d3, 0xff, 0x13 },
		{ 0x238e, 0x02, 0 }, { 0x238b, 0x01, 0x01 },
	};
	/* what Android's recording has and the iOS 16 probe never wrote */
	static const struct { uint16_t reg; uint8_t mask, value; } added[] = {
		{ 0x00b6, 0xc0, 0xc0 }, { 0x00b9, 0xc0, 0x00 }, { 0x0191, 0xff, 0x42 }, { 0x042b, 0xff, 0x09 },
		{ 0x230f, 0x20, 0x20 }, { 0x240b, 0xff, 0x80 }, { 0x240c, 0xff, 0xc0 },
		{ 0x2432, 0xff, 0x12 }, { 0x2433, 0xff, 0x60 }, { 0x243a, 0xff, 0x09 }, { 0x252a, 0xff, 0x13 },
	};
	uint32_t old[sizeof(offsets) / sizeof(offsets[0])], gpio_saved[2], control, cfg12;
	static const uint32_t gpio_off[2] = { 0x440, 0x450 }, gpio_mask[2] = { 0x0f0f0000, 0x0000ff00 },
	    gpio_mode[2] = { 0x01010000, 0x00001100 };
	bool old_live = false, new_live = false, full_live = false, tone_live = false, dma = false;
	uint32_t ul_con2 = 0;
	bool afe_written = false;
	unsigned mmio = 0;
	int id;

	au_pmif = ml_io_map(AU_PMIF_PA, 0x1000);
	volatile uint32_t *ring = (volatile uint32_t *)ml_io_map(AU_MIC_RING_PA, AU_MIC_RING_SIZE);
	if (!au_pmif || !ring) {
		printf("LAPIS MIC: map failed\n");
		return;
	}
	if ((id = au_pmic_rd(5, 0x0b)) != 0x69) {
		printf("LAPIS MIC: no MT6369 codec (id %#x)\n", id);
		return;
	}
	control = au_rd(au_afe, 0x4f30);
	if ((control & AU_MIC_ON) || (au_rd(au_afe, 0x4460) & AU_MIC_ON) || (au_rd(au_afe, 0x0bd0) & 1)) {
		printf("LAPIS MIC: skipped, the AFE is busy (VUL9 %#x DL0 %#x UL0 %#x)\n", control, au_rd(au_afe, 0x4460),
		    au_rd(au_afe, 0x0bd0));
		return;
	}
	printf("LAPIS MIC: probe, codec idle: 238b %#x 2509 %#x 250b %#x 2519 %#x 00b6 %#x 00b9 %#x 0191 %#x 042b %#x\n",
	    au_pmic_rd(5, 0x238b), au_pmic_rd(5, 0x2509), au_pmic_rd(5, 0x250b), au_pmic_rd(5, 0x2519),
	    au_pmic_rd(5, 0x00b6), au_pmic_rd(5, 0x00b9), au_pmic_rd(5, 0x0191), au_pmic_rd(5, 0x042b));
	au_mic_compare();

	/* the pins (AUD_CLK_MOSI 164, DAT_MOSI0 166, DAT_MISO0/1 170/171: function 1) */
	for (unsigned i = 0; i < 2; i++) {
		gpio_saved[i] = au_rd(au_gpio, gpio_off[i]);
		au_wr(au_gpio, gpio_off[i], (gpio_saved[i] & ~gpio_mask[i]) | gpio_mode[i]);
	}
	/* audio_h ungated, on 26 MHz as Android's capture */
	cfg12 = au_rd(au_topck, 0xd0);
	if (cfg12 & (1u << 23)) {
		au_wr(au_topck, 0xd8, 1u << 23);
	}
	/* (k121 moved audio_h to 26 MHz as Android's capture-only, and VUL9 never moved: kept on APLL2 from k122) */
	au_sleep_ms(1);
	printf("LAPIS MIC: CFG12 %#x -> %#x\n", cfg12, au_rd(au_topck, 0xd0));
	for (; mmio < sizeof(offsets) / sizeof(offsets[0]); mmio++) {
		old[mmio] = au_rd(au_afe, offsets[mmio]);
		au_wr(au_afe, offsets[mmio], values[mmio]);
	}
	/* k122: 0x0000 read 0x80 (Android 0) and 0x0014, 0x2500, 0x2520 did not hold what was written; VUL9 never moved,
	 * even with UL0's own sine. k123: all of Android's recording AFE written (0x0000 first), then read back */
	for (unsigned i = 0; i < sizeof(au_mic_afe_android) / sizeof(au_mic_afe_android[0]); i++) {
		au_mic_afe_saved[i] = au_rd(au_afe, au_mic_afe_android[i].reg);
		au_wr(au_afe, au_mic_afe_android[i].reg, au_mic_afe_android[i].value);
	}
	afe_written = true;
	{
		unsigned differ = 0;
		for (unsigned i = 0; i < sizeof(au_mic_afe_android) / sizeof(au_mic_afe_android[0]); i++) {
			uint32_t v = au_rd(au_afe, au_mic_afe_android[i].reg);
			if (v != au_mic_afe_android[i].value && ++differ <= 40) {
				printf("LAPIS MIC: afe %#x wrote %#x reads %#x (was %#x)\n", au_mic_afe_android[i].reg,
				    au_mic_afe_android[i].value, v, au_mic_afe_saved[i]);
			}
		}
		printf("LAPIS MIC: afe %u of %u registers do not hold Android's value\n", differ,
		    (unsigned)(sizeof(au_mic_afe_android) / sizeof(au_mic_afe_android[0])));
		lapis_log_flush_now();
	}
	/* the audio vote (MT6363 0x189a bit 0: set 0x189b), the codec's oscillator (SID 9 0x079e bit 2) */
	if (!(au_pmic_rd(4, 0x189a) & 1)) {
		(void)au_pmic_wr(4, 0x189b, 1);
	}
	(void)au_mic_set(9, 0x079e, 0x04, 0x04);
	/* the MTKAIF receiver on, as Android's trace */
	au_wr(au_afe, 0x1204, 0xb9);
	au_wr(au_afe, 0x1190, 0x80010000);
	au_wr(au_afe, 0x11f0, 0x80010000);
	for (unsigned i = 0; i < sizeof(codec) / sizeof(codec[0]); i++) {
		if (codec[i].reg == 0x230c) {
			au_wr(au_afe, 0x0bd0, 0x60401);    /* UL0 on, after the codec's clocks, before the bias */
		}
		if (!au_mic_set(5, codec[i].reg, codec[i].mask, codec[i].value)) {
			goto stop;
		}
		au_sleep_ms(2);
	}
	au_wr(au_afe, 0x4f30, AU_MIC_ON | 0x100a49);
	dma = true;
	printf("LAPIS MIC: VUL9 %#x, UL0 %#x, 1190 %#x\n", au_rd(au_afe, 0x4f30), au_rd(au_afe, 0x0bd0), au_rd(au_afe, 0x1190));
	au_sleep_ms(100);
	old_live = au_mic_measure(ring, "old");

	for (unsigned i = 0; i < sizeof(added) / sizeof(added[0]); i++) {
		if (!au_mic_set(5, added[i].reg, added[i].mask, added[i].value)) {
			goto stop;
		}
		au_sleep_ms(2);
	}
	au_sleep_ms(100);
	new_live = au_mic_measure(ring, "new");
	au_mic_compare();

	/* k122: every register of Android's recording written, in address order (0x00b6 through its SET register 0x00b7:
	 * k121's read-modify-write of 0x00b6 did not hold) */
	(void)au_pmic_wr(5, 0x00b7, 0xc0);
	for (unsigned i = 0; i < sizeof(au_mic_android) / sizeof(au_mic_android[0]); i++) {
		if (au_mic_android[i].reg == 0x00b6 || au_mic_android[i].reg == 0x00b9) {
			continue;
		}
		if (!au_mic_set(5, au_mic_android[i].reg, 0xff, au_mic_android[i].value)) {
			goto stop;
		}
		au_sleep_ms(1);
	}
	au_sleep_ms(100);
	full_live = au_mic_measure(ring, "full");
	au_mic_compare();

	/* the UL0 source's own sine (AFE_ADDA_UL0_SRC_CON2, as the iOS 16 probe's ul-tone): AFE -> VUL9 without the codec */
	ul_con2 = au_rd(au_afe, 0xbd8);
	au_wr(au_afe, 0xbd8, (1u << 27) | (6u << 21) | (1u << 16) | (3u << 12) | (6u << 9) | (1u << 4) | 3u);
	au_sleep_ms(60);
	tone_live = au_mic_measure(ring, "ul-tone");
	au_wr(au_afe, 0xbd8, ul_con2);
stop:
	if (dma) {
		au_wr(au_afe, 0x4f30, control);
	}
	while (au_mic_undone) {
		au_mic_undone--;
		if (!au_pmic_wr(au_mic_undo[au_mic_undone].sid, au_mic_undo[au_mic_undone].reg, au_mic_undo[au_mic_undone].old)) {
			au_mic_faults++;
		}
	}
	for (unsigned i = sizeof(au_mic_afe_android) / sizeof(au_mic_afe_android[0]); afe_written && i-- > 0;) {
		au_wr(au_afe, au_mic_afe_android[i].reg, au_mic_afe_saved[i]);
	}
	while (mmio) {
		mmio--;
		au_wr(au_afe, offsets[mmio], old[mmio]);
	}
	au_wr(au_afe, 0x0bd0, old[19]);
	for (unsigned i = 0; i < 2; i++) {
		au_wr(au_gpio, gpio_off[i], (au_rd(au_gpio, gpio_off[i]) & ~gpio_mask[i]) | (gpio_saved[i] & gpio_mask[i]));
	}
	if (cfg12 & (1u << 23)) {
		au_wr(au_topck, 0xd4, 1u << 23);
	}
	for (uint32_t i = 0; i < AU_MIC_RING_SIZE / 4; i++) {
		ring[i] = 0;
	}
	printf("LAPIS MIC: done: live: old %d, added %d, full %d, ul-tone %d; put back, %u faults\n",
	    old_live, new_live, full_live, tone_live, au_mic_faults);
	lapis_log_flush_now();
}

static void
au_mic_thread(void *arg __unused, wait_result_t wr __unused)
{
	int delay_s = 45;
	(void)PE_parse_boot_argn("lapismic_delay", &delay_s, sizeof(delay_s));
	au_sleep_ms((unsigned)delay_s * 1000u);
	au_mic_busy = 1;
	for (int i = 0; i < 300 && (!au_afe || !au_gpio || !au_topck || !au_scp); i++) {
		au_sleep_ms(100);     /* the speakers' thread maps them */
	}
	if (!au_afe || !au_gpio || !au_topck || !au_scp) {
		printf("LAPIS MIC: the speakers' thread has not mapped the AFE\n");
	} else if ((au_rd(au_scp, 0xe18) & 0xc0000000u) != 0xc0000000u) {
		printf("LAPIS MIC: audio domain off (PWR_CON %#x)\n", au_rd(au_scp, 0xe18));
	} else {
		if (!au_clocks_done) {
			au_clocks_on();
		}
		au_mic_probe();
	}
	au_mic_busy = 0;
	(void)thread_terminate(current_thread());
	thread_block(THREAD_CONTINUE_NULL);
}

void
hakios_lapis_sound_init(void)
{
	int enabled = 0;
	static bool started;
	thread_t thread;

	if (started) {
		return;
	}
	started = true;
	(void)PE_parse_boot_argn("lapissound", &enabled, sizeof(enabled));
	if (!enabled) {
		return;
	}
	if (PE_parse_boot_argn("lapissound_ceiling", &au_ceiling, sizeof(au_ceiling)) && au_ceiling > 32767) {
		au_ceiling = 32767;
	}
	printf("LAPIS SOUND: ceiling %u of 32768\n", au_ceiling);
	if (kernel_thread_start(au_thread, NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
		hakios_audio_set_sink("lapis speakers (TFA9865 x2)", lapis_sink);
		int mic = 0;
		(void)PE_parse_boot_argn("lapismic", &mic, sizeof(mic));
		if (mic && kernel_thread_start(au_mic_thread, NULL, &thread) == KERN_SUCCESS) {
			thread_deallocate(thread);
			printf("LAPIS MIC: probe in %s\n", "45 s (lapismic_delay=N)");
		}
	} else {
		printf("LAPIS SOUND: thread start failed\n");
	}
}

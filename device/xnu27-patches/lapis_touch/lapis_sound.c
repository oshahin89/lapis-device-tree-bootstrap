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
		/* the audio power domain is on after a reboot from Android (PWR_CON 0x1c001e18 = 0xc200000d) */
		uint32_t pwr = au_rd(au_scp, 0xe18);
		if ((pwr & 0xc0000000u) != 0xc0000000u) {
			printf("LAPIS SOUND: audio domain off (PWR_CON %#x): no sound this run\n", pwr);
			hakios_audio_set_sink("none", NULL);
			goto out;
		}
		/* APLL2 as mtk_pll_prepare: CON3 PWR_ON, ISO off, CON0 EN, tuner enable */
		au_wr(au_apmix, 0x358, au_rd(au_apmix, 0x358) | 1u);
		delay(1);
		au_wr(au_apmix, 0x358, au_rd(au_apmix, 0x358) & ~2u);
		delay(1);
		au_wr(au_apmix, 0x34c, au_rd(au_apmix, 0x34c) | 1u);
		au_wr(au_apmix, 0x00c, au_rd(au_apmix, 0x00c) | 2u);
		delay(30);
		au_wr(au_topck, 0x320, 0x23ffd);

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
	} else {
		printf("LAPIS SOUND: thread start failed\n");
	}
}

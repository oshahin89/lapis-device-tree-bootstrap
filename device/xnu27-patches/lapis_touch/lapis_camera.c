/*
 * lapis k170: the main (wide) camera, first steps -- boot-arg lapiscam=N.
 *
 * What the phone has (Android 2026-12-08, device/captures/lapis_camera_open_android_2026-12-08.txt and its device tree):
 *
 *   sensor        Samsung S5KHPE ("lapiss5khpewide_mipi_raw"; some phones an IMX882) on I2C8 (0x11e03000) at 0x10,
 *                 its ID 0x1b7e (Android: "i2c_write_id:0x20 sensor_id(cur/exp):0x1b7e/0x1b7e"), read here as the
 *                 16-bit register 0x0000 with a 16-bit address
 *   DVDD 0.95 V   ET5904 (WL2866D-like) channel 0, on I2C6 (0x11e01000, the speakers' bus) at 0x28
 *   AVDD 2.2 V    ET5904 channel 2
 *                 (Android's et5904.ko, read: the voltage of channel n is register 3+n, channels 0-1 600 mV + 6 mV a
 *                 step, channels 2-3 1200 mV + 12.5 mV a step, rounded up; register 0x0e bit n switches channel n)
 *   DOVDD 1.8 V   a fixed regulator that GPIO 23 switches (high = on)
 *   reset         GPIO 24 (high = running)
 *   MCLK 24 MHz   pin 96, function 1 (CMMCLK3); topckgen's camtg4: CLK_CFG_2 (0x10000030) bits 16-19 = 1 (univpll / 104),
 *                 gate bit 23 (set = off; _SET 0x34 / _CLR 0x38), CLK_CFG_UPDATE (0x10000004) bit 10
 *   AFVDD 2.8 V   MT6369's VIBR (the lens's motor): k203 switches it on for the VCM (vcm_on())
 *   order         reset low; DOVDD; DVDD; AVDD; reset high; MCLK -- as Android's do_hw_power_on; off the other way round
 *   I2C8's clock  imp_iic_wrap_w_s (0x11e04000) gate bit 3 (write 1 to +0xe04 = on)
 *
 *   lapiscam=1    a look, nothing switched: the gates, I2C6's and I2C8's timing registers, the pins, the ET5904's registers
 *   lapiscam=2    ... and the sensor powered up as Android does it, its ID read (three tries), and powered down
 *   lapiscam=3    k171: ... and Android's own writes replayed up to stream on (lapis_s5khpe_seq.h: the I2C trace of Android's
 *                 camera opening, 2026-12-08, its long writes filled from imgsensor.ko's tables; made by apply.py from
 *                 device/captures/lapis_s5khpe_stream_seq_2026-12-08.bin, not in the repository: Samsung's patch is
 *                 in it), the frame counter (0x0005) watched for 2 s, the stream stopped (0x0100 = 0) and powered down.
 *                 Long writes go as several of at most 6 data bytes at their own addresses (the FIFO is 8 deep).
 *
 *   lapiscam=4    k172: ... and before the replay the receiver made ready as Android's does it: MT6319's VBUCK1 (VMM,
 *                 SPMI slave 6: enable 0x1440 bit 0, voltage 0x1449 in 6.25 mV steps; 650 mV, cam's opp 2) on; the SPM
 *                 power domains CAM_VCORE (0x1c001e5c), CAM_MAIN (0xe48, its SRAM) and CSI_RX (0xe9c) on and their bus
 *                 protection (infracfg 0x10001c18/0x10001c28) released; topckgen's cam (312 MHz), seninf 0-3 (312 MHz)
 *                 and camtm clocks on, camsys_main's gates (0x1a000008/0x54) open; then lapis_seninf_seq.h (MediaTek's
 *                 own set-up of port 0 / C-PHY 3 trios / seninf 1 / mux 1 / cam mux 2, recorded on a PC) applied. While
 *                 the sensor streams, every 100 ms: the CSI MAC's frame/line numbers, packet status and IRQs, seninf
 *                 1's IRQs, mux 1's size meter, cam mux 2's IRQs and frame size. The domains stay on until reboot.
 *                 lapiscam_dt=0x2b|0x2d (default 0x2d, the data type Android's stream had).
 *
 *   lapiscam=5    k173: ... and CAMSV1 (0x1a100000, camsv-id 0, cam mux 2 -> its tag 2, as Android's route) writes frames
 *                 to memory: one buffer (a 1024x768 crop from the middle, RAW14 packed (RAW10 with lapiscam_dt=0x2b),
 *                 physically in one piece) given to it. Its registers as Android's were while the camera ran (the dump of
 *                 2026-12-08, tools/lapis_android_camsv_dump.sh): DMATOP's thresholds, the tag's FBC, grab window, format
 *                 and config, its WDMA address and stride, the group/first/last tag and DMA enable all of tag 2 alone;
 *                 Android's command queue (SCQ) not used: the registers written directly, the double buffer loaded by
 *                 toggling CAM_DB_EN. Its memory path: camsys_main's larb14 / camsv_top / cam2mm GALS / camsv_a gates
 *                 (opened in k172), cam_vcore's DCM (0x1b204000 + 0x2c bits 0-1) off, and SMI larb14 ports 0-1
 *                 (NON_SEC_CON 0x380/0x384, on Android 1 = through the IOMMU) set 0: the address given is physical.
 *                 k176: the buffer below 4 GB, in RAM that is not the kernel's (0xc0000000, lapiscam_buf=0x...):
 *                 k173's at 0x14a630000 stayed untouched though CAMSV counted a frame written (without the IOMMU the
 *                 larb seems to pass 32 bits of address), and the kernel has no RAM below 4 GB.
 *                 k177: k176 (0xc0000000) stayed untouched too. The SMI path as Android's: CAM_MAIN's bus protection
 *                 bit 29 (still set) released again with the camsys gates open, larb14 and the cam sub-commons set.
 *                 k178: k177 untouched too: the MM IOMMU's fault registers (and larb14's monitors) read before/after.
 *                 k179: no fault, but the IOMMU's table is at 0xc0000000 (where k176-k178's buffer was): the buffer at
 *                 0xcc000000, its addresses mapped 1:1 in that table (if unused), the TLB flushed.
 *                 k180: k179's table was empty, nothing written, no fault: the CAMSV/DMA/SCQ/camsys regions Android's
 *                 dump read are read here too while streaming (to compare); Android's DMATOP 0x98-0xb0 and the tag's
 *                 WDMA +0x18 (0) written.
 *                 k181: the diff with Android: GROUP_TAG1-3 0, 0x36c, camsys_main HALT_EN set; larb14's monitor counts
 *                 port 1's requests while streaming.
 *                 k182: k181's monitor: one whole frame (1376256 bytes) left port 1 and was lost after the larb with the
 *                 IOMMU bypassed; ports 0-1 now through the IOMMU (bank 0, 1:1 entries), its fault interrupts enabled.
 *                 k183: k182 faulted at VA 0xcc000000 (write): PT_BASE 0xc0000007 means a table at 0x7_c0000000 (no
 *                 RAM). The IOMMU gets its own table at 0xcb000000 with the buffer mapped 1:1.
 *                 k184: k183 read PT_BASE back as 0x7bf00000 and crashed after 1.7 s of streaming (frames into random
 *                 RAM?): IOMMU bypassed again (as k181), PT_BASE only probed (write, read, put back).
 *                 k185: k184 died before its stream too: writing PT_BASE kills iOS (the display uses that IOMMU).
 *                 PT_BASE left alone; LK's table at 0x7_c0000000 only read; IOMMU bypassed (as k181).
 *                 k186: k185 panicked at the camera's start with nothing logged: same steps, each line flushed at once.
 *                 k187: k186 died reading 0x7_c0000000 (no RAM): no reads through PT_BASE; PT_BASE write/read probes.
 *                 k188: k187 died on its first PT_BASE write: k183's steps (table zeroed first) again, lines flushed.
 *                 k189: k188 streamed safely and died only restoring PT_BASE; PT_BASE 0xcb000000 reads 0x7bf00000 =
 *                 iOS addresses are not bus addresses (offset 0x4f100000): table entries point at buffer - offset.
 *                 k190: no offset: 0x7bf00000 is GenieZone's protected IOMMU table (mtksmmu_protpgd), filled from
 *                 ours on the PT_BASE write; k189's entries landed in it. 1:1 entries, PT_BASE not put back.
 *                 k191: k190 still faulted: GenieZone copies a range only when asked (SMC HYP_PMM_HYPMMU_TYPE2_INV,
 *                 as Linux after each map): asked for the buffer, and IOVA_TO_PHYS read before/after.
 *                 k191: THE FIRST FRAME landed (344064 of 344064 words, no fault).
 *                 k192: the frame sent out through the log (base64, binned whole + centre crop).
 *                 k193: k192's frame (the stream's first; FBC: WCNT 1, 80 dropped) was cut into shifted bands: the
 *                 buffer is given only 1.2 s into the stream, so one settled frame is written.
 *                 k194: an exposure sweep (4 frames out as parts C-F) and /dev/hakios-camera (lapiscam=6: the stream
 *                 stays on). k195: the device is hakios's (RWFRAME1, RAW10) and made at init, for cameracaptured.
 *                 k201: the whole sensor (4080x3060) written, binned 2x2 to 2040x1530 for the device. k202: read cached.
 *                 k203: the lens's motor (VCM at 0x0c, AFVDD MT6369 VIBR): hakios's autofocus drives it.
 *                 While the sensor streams: CAMSV's FBC (read/write counts), done/err/SOF status, frame size; after: what
 *                 of the buffer was written and a few of its bytes.
 *
 * Done 40 s after boot (lapiscam_delay=N), once the speakers' driver has set up its amplifiers on I2C6, which it
 * then shares: the speakers' thread is not stopped meanwhile (a sound at that moment may cost one amplifier write).
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <kern/sched_prim.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>

#include <vm/vm_kern.h>
#include <vm/vm_kern_xnu.h>
#include <vm/memory_types.h>

#include <sys/conf.h>
#include <sys/uio.h>
#include <sys/ioccom.h>
#include <miscfs/devfs/devfs.h>
#include <sys/board/camera.h>
#include "kernel.h"
#include "cache.h"
#include "lapis_s5khpe_seq.h"
#include "lapis_seninf_seq.h"

/* k186: every camera line flushed to the sweetlog at once (k184/k185 died with their last lines still in memory) */
extern void lapis_log_flush_now(void);
#define printf(...) do { printf(__VA_ARGS__); lapis_log_flush_now(); } while (0)

extern vm_offset_t ml_io_map(vm_offset_t, vm_size_t);

void hakios_lapis_camera_init(void);

#define LC_GPIO_PA          0x10005000UL
#define LC_TOPCK_PA         0x10000000UL
#define LC_I2C6_PA          0x11e01000UL
#define LC_I2C8_PA          0x11e03000UL
#define LC_IICW_PA          0x11e04000UL        /* imp_iic_wrap_w_s: gates of I2C3/6/7/8 (bits 0-3) */

#define LC_PIN_DOVDD        23
#define LC_PIN_RESET        24
#define LC_PIN_MCLK         96

#define LC_SPM_PA           0x1c001000UL       /* scpsys: the power domains' PWR_CON */
#define LC_IFR_PA           0x10001000UL       /* infracfg_ao: bus protection */
#define LC_CAMSYS_PA        0x1a000000UL       /* camsys_main: its clock gates */
#define LC_SENINF_PA        0x1a00e000UL       /* seninf top .. cam mux (0x18000) */
#define LC_SENINF_SIZE      0x18000u
#define LC_CSIRX_PA         0x11c80000UL       /* CSI RX analog, D/C-PHY tops, CSI MACs (0x30000) */
#define LC_CSIRX_SIZE       0x30000u
#define LC_PMIF_PA          0x1cc04000UL
#define LC_PMIF_SW          (0x800u + 0x40u * 2u)   /* SWINF channel 2, as lapis_keys.c and lapis_sound.c */

#define LC_SV_PA            0x1a100000UL       /* CAMSV1 (camsv-id 0): base; its inner (loaded) copy at +0x8000 */
#define LC_SVDMA_PA         0x1a110000UL       /* its DMATOP; inner at +0x8000 */
#define LC_SVSCQ_PA         0x1a120000UL       /* its command queue (reset only) */
#define LC_LARB14_PA        0x1a002000UL       /* SMI larb14: CAMSV1's ports 0 (CQI) and 1 (WDMA) */
#define LC_CAMV_PA          0x1b204000UL       /* cam_vcore: DCM disable bits (= clock on) at 0x2c */
#define LC_SV_TAG           2u
#define LC_SV_INNER         0x8000u
#define LC_SV_W             4080u       /* k201: the whole sensor (k191-k200: 1024x768 from its centre) */
#define LC_SV_H             3060u
#define LC_SV_X             ((4080u - LC_SV_W) / 2u)
#define LC_SV_Y             ((3060u - LC_SV_H) / 2u)
#define LC_SV_FILL          0x5a5a5a5au

#define LC_PD_CAM_MAIN      0xe48
#define LC_PD_CAM_VCORE     0xe5c
#define LC_PD_CSI_RX        0xe9c

#define LC_LDO_ADDR         0x28
#define LC_SENSOR_ADDR      0x10
#define LC_SENSOR_ID        0x1b7e

/* MediaTek I2C (i2c-mt65xx v2 registers, as lapis_sound.c) */
#define I2_DATA_PORT        0x00
#define I2_INTR_MASK        0x08
#define I2_INTR_STAT        0x0c
#define I2_CONTROL          0x10
#define I2_TRANSFER_LEN     0x14
#define I2_TRANSAC_LEN      0x18
#define I2_TIMING           0x20
#define I2_START            0x24
#define I2_EXT_CONF         0x28
#define I2_LTIMING          0x2c
#define I2_HS               0x30
#define I2_IO_CONFIG        0x34
#define I2_FIFO_ADDR_CLR    0x38
#define I2_TRANSFER_LEN_AUX 0x44
#define I2_CLOCK_DIV        0x48
#define I2_AC_TIMING        0x80
#define I2_SLAVE_ADDR       0x94
#define I2_FIFO_STAT        0xf4
#define I2_CTL_RS           (1u << 1)
#define I2_CTL_DIR_CHANGE   (1u << 4)
#define I2_CTL_ACKERR_DET   (1u << 5)
#define I2_INT_COMP         (1u << 0)
#define I2_INT_ACKERR       (1u << 1)
#define I2_INT_HS_NACKERR   (1u << 2)
#define I2_INT_RS           (1u << 4)
#define I2_INT_ALL          (I2_INT_RS | I2_INT_HS_NACKERR | I2_INT_ACKERR | I2_INT_COMP)
#define I2_FS_START_CON     0x1800

static vm_offset_t lc_gpio, lc_topck, lc_i2c6, lc_i2c8, lc_iicw;
static vm_offset_t lc_spm, lc_ifr, lc_cam, lc_seninf, lc_csirx, lc_pmif;
static int lc_mode, lc_delay = 40, lc_dt = 0x2d;
static vm_offset_t lc_sv, lc_svdma, lc_svscq, lc_larb, lc_camv, lc_buf;
static uint64_t lc_buf_pa;
static uint32_t lc_stride, lc_buf_size;
extern lck_mtx_t lapis_pmif_lock;
static unsigned lc_errors;
static int lc_sleep_chan;

static uint32_t
lc_rd(vm_offset_t base, uint32_t off)
{
	uint32_t v = *(volatile uint32_t *)(base + off);
	__asm__ volatile("dmb oshld" ::: "memory");
	return v;
}

static void
lc_wr(vm_offset_t base, uint32_t off, uint32_t value)
{
	__asm__ volatile("dmb oshst" ::: "memory");
	*(volatile uint32_t *)(base + off) = value;
	__asm__ volatile("dsb osh" ::: "memory");
}

static void
lc_sleep_ms(unsigned ms)
{
	uint64_t deadline;

	clock_interval_to_deadline(ms, NSEC_PER_MSEC, &deadline);
	(void)assert_wait_deadline(&lc_sleep_chan, THREAD_UNINT, deadline);
	thread_block(THREAD_CONTINUE_NULL);
}

/* ---- I2C ---------------------------------------------------------------------------------------- */

static uint32_t
i2r(vm_offset_t bus, uint32_t off)
{
	uint32_t v = *(volatile uint16_t *)(bus + off);
	__asm__ volatile("dmb oshld" ::: "memory");
	return v;
}

static void
i2w(vm_offset_t bus, uint32_t off, uint32_t value)
{
	__asm__ volatile("dmb oshst" ::: "memory");
	*(volatile uint16_t *)(bus + off) = (uint16_t)value;
	__asm__ volatile("dsb osh" ::: "memory");
}

static void
i2w8(vm_offset_t bus, uint8_t value)
{
	__asm__ volatile("dmb oshst" ::: "memory");
	*(volatile uint8_t *)(bus + I2_DATA_PORT) = value;
	__asm__ volatile("dsb osh" ::: "memory");
}

static void
i2_setup(vm_offset_t bus, uint32_t addr7, bool wrrd)
{
	uint32_t c = (i2r(bus, I2_CONTROL) & ~(I2_CTL_DIR_CHANGE | I2_CTL_RS)) | I2_CTL_ACKERR_DET;

	i2w(bus, I2_CONTROL, wrrd ? (c | I2_CTL_DIR_CHANGE | I2_CTL_RS) : c);
	i2w(bus, I2_EXT_CONF, I2_FS_START_CON);
	i2w(bus, I2_SLAVE_ADDR, addr7 << 1);
	i2w(bus, I2_INTR_STAT, I2_INT_ALL);
	i2w(bus, I2_FIFO_ADDR_CLR, 1);
	i2w(bus, I2_INTR_MASK, I2_INT_ALL);
}

static bool
i2_go(vm_offset_t bus, uint32_t *status)
{
	uint32_t st = 0;

	i2w(bus, I2_START, 1);
	for (unsigned i = 0; i < 20000; i++) {
		st = i2r(bus, I2_INTR_STAT);
		if (st & (I2_INT_COMP | I2_INT_ACKERR | I2_INT_HS_NACKERR)) {
			break;
		}
		delay(1);
	}
	i2w(bus, I2_INTR_STAT, I2_INT_ALL);
	if (status != NULL) {
		*status = st;
	}
	if (!(st & I2_INT_COMP) || (st & (I2_INT_ACKERR | I2_INT_HS_NACKERR))) {
		lc_errors++;
		return false;
	}
	return true;
}

/* ADDR bytes of register address, then N bytes read (big-endian into the result); -1 on an error */
static int64_t
i2_read(vm_offset_t bus, uint32_t addr7, uint32_t reg, unsigned addr_bytes, unsigned n, uint32_t *status)
{
	uint32_t count;
	int64_t value = 0;

	i2_setup(bus, addr7, true);
	i2w(bus, I2_TRANSFER_LEN, addr_bytes);
	i2w(bus, I2_TRANSFER_LEN_AUX, n);
	i2w(bus, I2_TRANSAC_LEN, 2);
	if (addr_bytes == 2) {
		i2w8(bus, (uint8_t)(reg >> 8));
	}
	i2w8(bus, (uint8_t)reg);
	if (!i2_go(bus, status)) {
		return -1;
	}
	count = i2r(bus, I2_FIFO_STAT) & 0xfu;
	if (count < n || count > n + addr_bytes) {
		lc_errors++;
		return -1;
	}
	for (; count > n; count--) {
		(void)i2r(bus, I2_DATA_PORT);   /* (as tfa_read: bytes of the address may be left) */
	}
	for (unsigned i = 0; i < n; i++) {
		value = (value << 8) | (i2r(bus, I2_DATA_PORT) & 0xffu);
	}
	return value;
}

static bool
i2_write8(vm_offset_t bus, uint32_t addr7, uint8_t reg, uint8_t value)
{
	i2_setup(bus, addr7, false);
	i2w(bus, I2_TRANSFER_LEN_AUX, 0);
	i2w(bus, I2_TRANSFER_LEN, 2);
	i2w(bus, I2_TRANSAC_LEN, 1);
	i2w8(bus, reg);
	i2w8(bus, value);
	return i2_go(bus, NULL);
}

/* a write of LEN bytes (the register address first, as the trace has them); long ones in pieces of 6 data bytes */
static bool
i2_write_buf(vm_offset_t bus, uint32_t addr7, const uint8_t *b, unsigned len)
{
	if (len <= 8) {
		i2_setup(bus, addr7, false);
		i2w(bus, I2_TRANSFER_LEN_AUX, 0);
		i2w(bus, I2_TRANSFER_LEN, len);
		i2w(bus, I2_TRANSAC_LEN, 1);
		for (unsigned i = 0; i < len; i++) {
			i2w8(bus, b[i]);
		}
		return i2_go(bus, NULL);
	}
	uint32_t reg = (uint32_t)b[0] << 8 | b[1];

	for (unsigned off = 2; off < len; off += 6) {
		uint8_t piece[8];
		unsigned n = len - off < 6 ? len - off : 6;

		piece[0] = (uint8_t)((reg + off - 2) >> 8);
		piece[1] = (uint8_t)(reg + off - 2);
		for (unsigned i = 0; i < n; i++) {
			piece[2 + i] = b[off + i];
		}
		if (!i2_write_buf(bus, addr7, piece, 2 + n)) {
			return false;
		}
	}
	return true;
}

/* ---- pins, clock, the ET5904 ------------------------------------------------------------------------ */

static void
pin_mode(unsigned pin, uint32_t mode)
{
	uint32_t off = 0x300 + (pin / 8) * 0x10, sh = (pin % 8) * 4;

	lc_wr(lc_gpio, off, (lc_rd(lc_gpio, off) & ~(0xfu << sh)) | (mode << sh));
}

static uint32_t
pin_mode_of(unsigned pin)
{
	return (lc_rd(lc_gpio, 0x300 + (pin / 8) * 0x10) >> ((pin % 8) * 4)) & 0xfu;
}

static void
pin_out(unsigned pin, bool high)
{
	uint32_t bit = 1u << (pin % 32), bank = (pin / 32) * 0x10;

	pin_mode(pin, 0);
	lc_wr(lc_gpio, 0x100 + bank, high ? (lc_rd(lc_gpio, 0x100 + bank) | bit) : (lc_rd(lc_gpio, 0x100 + bank) & ~bit));
	lc_wr(lc_gpio, bank, lc_rd(lc_gpio, bank) | bit);
}

static void
pin_say(unsigned pin, const char *name)
{
	uint32_t bit = 1u << (pin % 32), bank = (pin / 32) * 0x10;

	printf("LAPIS CAM: pin %u (%s): mode %u, %s, out %u, in %u\n", pin, name, pin_mode_of(pin),
	    (lc_rd(lc_gpio, bank) & bit) ? "output" : "input", (lc_rd(lc_gpio, 0x100 + bank) & bit) ? 1 : 0,
	    (lc_rd(lc_gpio, 0x200 + bank) & bit) ? 1 : 0);
}

static void
mclk(bool on)
{
	if (on) {
		lc_wr(lc_topck, 0x38, 0xfu << 16);              /* CLK_CFG_2_CLR: camtg4's parent bits */
		lc_wr(lc_topck, 0x34, 1u << 16);                /* CLK_CFG_2_SET: parent 1, univpll / 104 = 24 MHz */
		lc_wr(lc_topck, 0x38, 1u << 23);                /* gate off = clock on */
		lc_wr(lc_topck, 0x04, 1u << 10);                /* CLK_CFG_UPDATE: camtg4 */
		pin_mode(LC_PIN_MCLK, 1);
	} else {
		pin_mode(LC_PIN_MCLK, 0);
		lc_wr(lc_topck, 0x34, 1u << 23);                /* gate on = clock off */
		lc_wr(lc_topck, 0x04, 1u << 10);
	}
}

/* channel n to UV microvolts (rounded up as Android's driver) and on, or off */
static bool
ldo(unsigned n, uint32_t uv, bool on)
{
	int64_t en = i2_read(lc_i2c6, LC_LDO_ADDR, 0x0e, 1, 1, NULL);

	if (en < 0) {
		printf("LAPIS CAM: ET5904: the enable register does not read\n");
		return false;
	}
	if (on) {
		uint32_t code = n < 2 ? (uv - 600000 + 5999) / 6000 : (uv - 1200000 + 12499) / 12500;

		if (!i2_write8(lc_i2c6, LC_LDO_ADDR, (uint8_t)(3 + n), (uint8_t)code) ||
		    !i2_write8(lc_i2c6, LC_LDO_ADDR, 0x0e, (uint8_t)(en | (1u << n)))) {
			printf("LAPIS CAM: ET5904: channel %u not switched on\n", n);
			return false;
		}
		printf("LAPIS CAM: ET5904: channel %u on, %u uV (code %u)\n", n, uv, code);
	} else {
		(void)i2_write8(lc_i2c6, LC_LDO_ADDR, 0x0e, (uint8_t)(en & ~(1u << n)));
	}
	return true;
}

static void
i2c_say(const char *name, vm_offset_t bus)
{
	printf("LAPIS CAM: %s: control %#x timing %#x ltiming %#x hs %#x io %#x clock_div %#x ac_timing %#x ext %#x\n", name,
	    i2r(bus, I2_CONTROL), i2r(bus, I2_TIMING), i2r(bus, I2_LTIMING), i2r(bus, I2_HS), i2r(bus, I2_IO_CONFIG),
	    i2r(bus, I2_CLOCK_DIV), i2r(bus, I2_AC_TIMING), i2r(bus, I2_EXT_CONF));
}

/* I2C8 timed as I2C6 is (Android's/LK's 400 kHz on the speakers' bus) */
static void
i2c8_timing_from_i2c6(void)
{
	static const uint32_t regs[] = { I2_TIMING, I2_LTIMING, I2_HS, I2_IO_CONFIG, I2_CLOCK_DIV, I2_AC_TIMING };

	for (unsigned i = 0; i < sizeof(regs) / sizeof(regs[0]); i++) {
		i2w(lc_i2c8, regs[i], i2r(lc_i2c6, regs[i]));
	}
}

/* ---- the test ------------------------------------------------------------------------------------------ */

static void
look(void)
{
	printf("LAPIS CAM: I2C3/6/7/8 gates (imp_iic_wrap_w_s +0xe00) %#x; topckgen CLK_CFG_2 %#x\n", lc_rd(lc_iicw, 0xe00),
	    lc_rd(lc_topck, 0x30));
	pin_say(LC_PIN_DOVDD, "DOVDD switch");
	pin_say(LC_PIN_RESET, "reset");
	pin_say(LC_PIN_MCLK, "MCLK");
	i2c_say("I2C6", lc_i2c6);
	for (unsigned r = 0; r < 0x10; r++) {
		uint32_t st = 0;
		int64_t v = i2_read(lc_i2c6, LC_LDO_ADDR, r, 1, 1, &st);

		printf("LAPIS CAM: ET5904 reg %#04x = %s%#llx (status %#x)\n", r, v < 0 ? "ERROR " : "", (unsigned long long)(v < 0 ? 0 : v),
		    st);
	}
}

static void
power(bool on)
{
	if (on) {
		pin_out(LC_PIN_RESET, false);
		lc_sleep_ms(1);
		pin_out(LC_PIN_DOVDD, true);
		lc_sleep_ms(1);
		(void)ldo(0, 950000, true);     /* DVDD */
		lc_sleep_ms(2);
		(void)ldo(2, 2200000, true);    /* AVDD */
		lc_sleep_ms(2);
		pin_out(LC_PIN_RESET, true);
		lc_sleep_ms(1);
		mclk(true);
		lc_sleep_ms(10);
	} else {
		mclk(false);
		lc_sleep_ms(1);
		pin_out(LC_PIN_RESET, false);
		lc_sleep_ms(1);
		(void)ldo(2, 0, false);
		(void)ldo(0, 0, false);
		pin_out(LC_PIN_DOVDD, false);
	}
}

/* ---- k172: the receiver --------------------------------------------------------------------------------- */

static bool
lc_pmif_wait(uint32_t fsm)
{
	for (unsigned i = 0; i < 2000; i++) {
		if (((lc_rd(lc_pmif, LC_PMIF_SW + 0x28) >> 1) & 7u) == fsm) {
			return true;
		}
		delay(1);
	}
	return false;
}

static int
lc_pmic_rd(uint32_t sid, uint32_t addr)
{
	int v = -1;

	lck_mtx_lock(&lapis_pmif_lock);
	if (lc_pmif_wait(0)) {
		lc_wr(lc_pmif, LC_PMIF_SW + 0x00, (3u << 30) | (sid << 24) | (addr & 0xffffu));
		if (lc_pmif_wait(6)) {
			v = (int)(lc_rd(lc_pmif, LC_PMIF_SW + 0x14) & 0xffu);
			lc_wr(lc_pmif, LC_PMIF_SW + 0x24, 1);
		}
	}
	lck_mtx_unlock(&lapis_pmif_lock);
	return v;
}

static bool
lc_pmic_wr(uint32_t sid, uint32_t addr, uint8_t value)
{
	bool ok = false;

	lck_mtx_lock(&lapis_pmif_lock);
	if (lc_pmif_wait(0)) {
		lc_wr(lc_pmif, LC_PMIF_SW + 0x04, value);
		lc_wr(lc_pmif, LC_PMIF_SW + 0x00, (3u << 30) | (1u << 29) | (sid << 24) | (addr & 0xffffu));
		ok = lc_pmif_wait(0);
	}
	lck_mtx_unlock(&lapis_pmif_lock);
	return ok;
}

/* MT6319 (SPMI 6) VBUCK1 = VMM, the camera domains' supply (Android: "cam-main-supply", off until the camera opens) */
static bool
vmm_on(void)
{
	int en = lc_pmic_rd(6, 0x1440), sel = lc_pmic_rd(6, 0x1449), st = lc_pmic_rd(6, 0x149d);

	printf("LAPIS CAM: VMM (MT6319 VBUCK1) as found: enable reg %#x, voltage %#x (%d uV), status %#x\n", en, sel,
	    sel < 0 ? -1 : sel * 6250, st);
	if (en < 0 || sel < 0) {
		printf("LAPIS CAM: VMM: MT6319 does not answer: stopping\n");
		return false;
	}
	if (!lc_pmic_wr(6, 0x1449, 0x68)) {             /* 650000 uV / 6250 */
		printf("LAPIS CAM: VMM: voltage not written: stopping\n");
		return false;
	}
	lc_sleep_ms(1);
	if (!(en & 1) && !lc_pmic_wr(6, 0x1440, (uint8_t)(en | 1))) {
		printf("LAPIS CAM: VMM: enable not written: stopping\n");
		return false;
	}
	lc_sleep_ms(2);
	en = lc_pmic_rd(6, 0x1440);
	sel = lc_pmic_rd(6, 0x1449);
	st = lc_pmic_rd(6, 0x149d);
	printf("LAPIS CAM: VMM now: enable reg %#x, voltage %#x (%d uV), status %#x\n", en, sel, sel < 0 ? -1 : sel * 6250, st);
	return en >= 0 && (en & 1);
}

static bool
lc_wait_bits(vm_offset_t base, uint32_t off, uint32_t mask, uint32_t want, unsigned us)
{
	for (unsigned i = 0; i < us; i++) {
		if ((lc_rd(base, off) & mask) == want) {
			return true;
		}
		delay(1);
	}
	return (lc_rd(base, off) & mask) == want;
}

/* mtk-scpsys.c's scpsys_power_on for an MTK_SCPD_IS_PWR_CON_ON domain */
static bool
pd_on(const char *name, uint32_t off, bool sram)
{
	uint32_t v = lc_rd(lc_spm, off);

	printf("LAPIS CAM: power domain %s (%#x) as found %#x\n", name, off, v);
	if ((v & 0xc0000000u) == 0xc0000000u && (v & 0x13u) == 0x01u && (!sram || !(v & (1u << 8)))) {
		printf("LAPIS CAM: power domain %s already on\n", name);
		return true;
	}
	v |= 1u << 2;                                   /* PWR_ON */
	lc_wr(lc_spm, off, v);
	if (!lc_wait_bits(lc_spm, off, 1u << 30, 1u << 30, 1000)) {
		printf("LAPIS CAM: power domain %s: no PWR_ACK (%#x): stopping\n", name, lc_rd(lc_spm, off));
		return false;
	}
	delay(50);
	v |= 1u << 3;                                   /* PWR_ON_2ND */
	lc_wr(lc_spm, off, v);
	if (!lc_wait_bits(lc_spm, off, 1u << 31, 1u << 31, 1000)) {
		printf("LAPIS CAM: power domain %s: no PWR_ACK_2ND (%#x): stopping\n", name, lc_rd(lc_spm, off));
		return false;
	}
	v &= ~(1u << 4);                                /* clocks in */
	lc_wr(lc_spm, off, v);
	v &= ~(1u << 1);                                /* isolation off */
	lc_wr(lc_spm, off, v);
	v |= 1u << 0;                                   /* out of reset */
	lc_wr(lc_spm, off, v);
	if (sram) {
		v &= ~(1u << 8);                            /* SRAM power down off */
		lc_wr(lc_spm, off, v);
		if (!lc_wait_bits(lc_spm, off, 1u << 12, 0, 1000)) {
			printf("LAPIS CAM: power domain %s: SRAM ack stays (%#x)\n", name, lc_rd(lc_spm, off));
		}
	}
	printf("LAPIS CAM: power domain %s now %#x\n", name, lc_rd(lc_spm, off));
	return true;
}

static void
bus_prot_say(const char *when)
{
	printf("LAPIS CAM: bus protection %s: mm0 en %#x sta %#x, mm1 en %#x sta %#x\n", when, lc_rd(lc_ifr, 0xc10),
	    lc_rd(lc_ifr, 0xc1c), lc_rd(lc_ifr, 0xc20), lc_rd(lc_ifr, 0xc2c));
}

/* one topckgen mux: parent sel (width bits at lsb), its gate bit pdn cleared, then the update bit */
static void
top_mux(const char *name, uint32_t cfg, unsigned lsb, unsigned width, int sel, unsigned pdn, uint32_t upd, unsigned upd_bit)
{
	uint32_t before = lc_rd(lc_topck, cfg), field = ((1u << width) - 1u) << lsb;

	if (sel >= 0) {
		lc_wr(lc_topck, cfg + 8, field);                    /* _CLR */
		lc_wr(lc_topck, cfg + 4, (uint32_t)sel << lsb);     /* _SET */
	}
	lc_wr(lc_topck, cfg + 8, 1u << pdn);                    /* ungate */
	lc_wr(lc_topck, upd, 1u << upd_bit);
	printf("LAPIS CAM: clock %s: CLK_CFG %#x: %#x -> %#x\n", name, cfg, before, lc_rd(lc_topck, cfg));
}

static bool
receiver_power(void)
{
	if (!vmm_on()) {
		return false;
	}
	bus_prot_say("as found");
	if (!pd_on("CAM_VCORE", LC_PD_CAM_VCORE, false)) {
		return false;
	}
	lc_wr(lc_ifr, 0xc18, 1u << 31);                 /* CAM_VCORE's, as scpsys does (the 2nd first) */
	lc_wr(lc_ifr, 0xc28, (1u << 9) | (1u << 10));
	top_mux("cam (univpll_d4_d2, 312 MHz)", 0x100, 0, 4, 8, 7, 0x8, 29);
	top_mux("camtm", 0x100, 16, 2, -1, 23, 0xc, 0);
	if (!pd_on("CAM_MAIN", LC_PD_CAM_MAIN, true)) {
		return false;
	}
	lc_wr(lc_ifr, 0xc18, (1u << 29) | (1u << 30));
	if (!pd_on("CSI_RX", LC_PD_CSI_RX, false)) {
		return false;
	}
	bus_prot_say("released");
	top_mux("seninf (univpll_d4_d2)", 0x90, 24, 3, 3, 31, 0x8, 4);
	top_mux("seninf1", 0xa0, 0, 3, 3, 7, 0x8, 5);
	top_mux("seninf2", 0xa0, 8, 3, 3, 15, 0x8, 6);
	top_mux("seninf3", 0xa0, 16, 3, 3, 23, 0x8, 7);
	printf("LAPIS CAM: camsys_main gates as found %#x %#x\n", lc_rd(lc_cam, 0x0), lc_rd(lc_cam, 0x4c));
	lc_wr(lc_cam, 0x8, 0xffffffffu);
	lc_wr(lc_cam, 0x54, 0xffffffffu);
	printf("LAPIS CAM: camsys_main gates now %#x %#x\n", lc_rd(lc_cam, 0x0), lc_rd(lc_cam, 0x4c));
	return true;
}

static vm_offset_t
seninf_reg(uint32_t pa, uint32_t *off)
{
	if (pa >= LC_SENINF_PA && pa < LC_SENINF_PA + LC_SENINF_SIZE) {
		*off = pa - (uint32_t)LC_SENINF_PA;
		return lc_seninf;
	}
	if (pa >= LC_CSIRX_PA && pa < LC_CSIRX_PA + LC_CSIRX_SIZE) {
		*off = pa - (uint32_t)LC_CSIRX_PA;
		return lc_csirx;
	}
	return 0;
}

static void
receiver_setup(void)
{
	const struct lapis_seninf_op *seq = lc_dt == 0x2b ? lapis_seninf_seq_2b : lapis_seninf_seq_2d;
	unsigned n = lc_dt == 0x2b ? sizeof(lapis_seninf_seq_2b) / sizeof(seq[0]) : sizeof(lapis_seninf_seq_2d) / sizeof(seq[0]);
	unsigned done = 0, skipped = 0;

	printf("LAPIS CAM: seninf as found: top %#x, csi2 en %#x, mux1 ctrl %#x, cam mux 2 ctrl %#x; csi0a ana0 %#x\n",
	    lc_rd(lc_seninf, 0x0), lc_rd(lc_seninf, 0xa00), lc_rd(lc_seninf, 0x1d00), lc_rd(lc_seninf, 0x17080),
	    lc_rd(lc_csirx, 0x0));
	for (unsigned i = 0; i < n; i++) {
		uint32_t off = 0;
		vm_offset_t b;

		if (seq[i].pa == 0) {
			delay(seq[i].value);
			continue;
		}
		b = seninf_reg(seq[i].pa, &off);
		if (b == 0) {
			skipped++;
			continue;
		}
		if (seq[i].mask == 0xffffffffu) {
			lc_wr(b, off, seq[i].value);
		} else {
			lc_wr(b, off, (lc_rd(b, off) & ~seq[i].mask) | seq[i].value);
		}
		done++;
	}
	lc_wr(lc_seninf, 0x1d00 + 0xa8, lc_rd(lc_seninf, 0x1d00 + 0xa8) | 1u);    /* mux 1's frame size meter */
	printf("LAPIS CAM: MediaTek's seninf set-up (DT %#x): %u register operations, %u skipped; csi2 en %#x, mux1 ctrl %#x, "
	    "cam mux 2 ctrl %#x, csi0a ana0 %#x ana2/3/4 %#x %#x %#x\n", lc_dt, done, skipped, lc_rd(lc_seninf, 0xa00),
	    lc_rd(lc_seninf, 0x1d00), lc_rd(lc_seninf, 0x17080), lc_rd(lc_csirx, 0x0), lc_rd(lc_csirx, 0x8), lc_rd(lc_csirx, 0xc),
	    lc_rd(lc_csirx, 0x10));
}

static void
receiver_watch(unsigned i)
{
	uint32_t mac_irq = lc_rd(lc_csirx, 0x50c8), lf = lc_rd(lc_csirx, 0x50d0), pkt = lc_rd(lc_csirx, 0x50d4);
	uint32_t pcnt = lc_rd(lc_csirx, 0x50dc), csi2_irq = lc_rd(lc_seninf, 0xa00 + 0xc8);
	uint32_t mux_irq = lc_rd(lc_seninf, 0x1d00 + 0x18), mux_size = lc_rd(lc_seninf, 0x1d00 + 0x30);
	uint32_t hv = lc_rd(lc_seninf, 0x1d00 + 0xb0), hb = lc_rd(lc_seninf, 0x1d00 + 0xb4);
	uint32_t vv = lc_rd(lc_seninf, 0x1d00 + 0xb8), vb = lc_rd(lc_seninf, 0x1d00 + 0xbc);
	uint32_t cm_irq = lc_rd(lc_seninf, 0x17080 + 0x0c), cm_res = lc_rd(lc_seninf, 0x17080 + 0x18);
	uint32_t cm_err = lc_rd(lc_seninf, 0x17080 + 0x1c);

	printf("LAPIS CAM: rx %u ms: mac irq %#x frame/line %#x packet %#x count %#x | seninf1 irq %#x | mux1 irq %#x size %#x "
	    "h %u+%u v %u+%u | cam mux 2 irq %#x res %#x err %#x\n", i * 100, mac_irq, lf, pkt, pcnt, csi2_irq, mux_irq, mux_size,
	    hv, hb, vv, vb, cm_irq, cm_res, cm_err);
	lc_wr(lc_csirx, 0x50c8, 0xffffffffu);
	lc_wr(lc_seninf, 0xa00 + 0xc8, 0xffffffffu);
	lc_wr(lc_seninf, 0x1d00 + 0x18, 0xffffffffu);
	lc_wr(lc_seninf, 0x17080 + 0x0c, 0x103);
}

static uint32_t
sv_tag(uint32_t off)
{
	return off + 0x40u * LC_SV_TAG;
}

static bool
sv_poll(vm_offset_t b, uint32_t off, uint32_t bit, const char *what)
{
	for (unsigned i = 0; i < 1000; i++) {
		if (lc_rd(b, off) & bit) {
			return true;
		}
		delay(10);
	}
	printf("LAPIS CAM: CAMSV %s reset did not finish (%#x)\n", what, lc_rd(b, off));
	return false;
}

static void
sv_reset(void)
{
	lc_wr(lc_svdma, 0x20, 0);
	lc_wr(lc_svdma, 0x20, 1);
	(void)sv_poll(lc_svdma, 0x20, 2, "DMA");
	lc_wr(lc_sv, 0x7c, 0);                  /* DCM_DIS */
	lc_wr(lc_sv, 0x1d0, 0);                 /* SW_CTL */
	lc_wr(lc_sv, 0x1d0, 1);
	lc_wr(lc_svdma, 0x20, 0);
	lc_wr(lc_sv, 0x1d0, 0);
	lc_wr(lc_svscq, 0x10, 0);
	lc_wr(lc_svscq, 0x10, 1);
	(void)sv_poll(lc_svscq, 0x10, 2, "SCQ");
	lc_wr(lc_svscq, 0x10, 0);
}

static void
sv_say(const char *when)
{
	vm_offset_t in = lc_sv + LC_SV_INNER, din = lc_svdma + LC_SV_INNER;

	printf("LAPIS CAM: CAMSV %s: sen %#x vf %#x db %#x dma_en %#x group %#x first/last %#x/%#x | tag %u: fbc %#x/%#x "
	    "grab %#x/%#x fmt %#x cfg %#x | wdma %#x:%#x basic %#x | inner: dma_en %#x fbc %#x/%#x grab %#x fmt %#x wdma %#x:%#x "
	    "basic %#x\n", when, lc_rd(lc_sv, 0x140), lc_rd(lc_sv, 0x148), lc_rd(lc_sv, 0x1b4), lc_rd(lc_sv, 0x40), lc_rd(lc_sv, 0x1b8),
	    lc_rd(lc_sv, 0x1cc), lc_rd(lc_sv, 0x1c8), LC_SV_TAG, lc_rd(lc_sv, sv_tag(0x540)), lc_rd(lc_sv, sv_tag(0x544)),
	    lc_rd(lc_sv, sv_tag(0x548)), lc_rd(lc_sv, sv_tag(0x54c)), lc_rd(lc_sv, sv_tag(0x554)), lc_rd(lc_sv, sv_tag(0x55c)),
	    lc_rd(lc_svdma, sv_tag(0x204)), lc_rd(lc_svdma, sv_tag(0x200)), lc_rd(lc_svdma, sv_tag(0x210)), lc_rd(in, 0x40),
	    lc_rd(in, sv_tag(0x540)), lc_rd(in, sv_tag(0x544)), lc_rd(in, sv_tag(0x548)), lc_rd(in, sv_tag(0x554)),
	    lc_rd(din, sv_tag(0x204)), lc_rd(din, sv_tag(0x200)), lc_rd(din, sv_tag(0x210)));
}

/*
 * k176: the frame buffer in RAM below 4 GB that is not the kernel's. k173's buffer (kernel memory, 0x14a630000) stayed
 * untouched though CAMSV counted a frame written: without the IOMMU the larb seems to pass 32 bits of address. The
 * kernel's RAM begins at 0x140000000 (all of it above 4 GB: k174/k175 could not get any below), but 0x40000000-
 * 0x13fffffff is RAM no one uses under iOS once the shim has run; Android's /proc/iomem has 0xc0000000-0xcfffffff as
 * plain System RAM (no reservation in it). lapiscam_buf=0x... moves it. Mapped uncached (write-combining), so
 * neither side needs the caches cleaned.
 */
static uint64_t lc_buf_want = 0xcc000000ULL;     /* k179: 0xc0000000 is the IOMMU's page table (PT_BASE 0xc0000007) */

static void
sv_reserve(void)
{
	unsigned bits = lc_dt == 0x2b ? 10u : 14u;

	lc_stride = (LC_SV_W * bits / 8u + 63u) & ~63u;
	lc_buf_size = (lc_stride * LC_SV_H + PAGE_MASK) & ~(uint32_t)PAGE_MASK;
	if (lc_buf_want < 0x40000000ULL || lc_buf_want + lc_buf_size > 0x140000000ULL || (lc_buf_want & PAGE_MASK) != 0) {
		printf("LAPIS CAM: frame buffer %#llx is not in the RAM below the kernel's: not used\n",
		    (unsigned long long)lc_buf_want);
		return;
	}
	lc_buf = ml_io_map_unmappable((vm_offset_t)lc_buf_want, lc_buf_size, VM_WIMG_WCOMB);
	if (lc_buf == 0) {
		printf("LAPIS CAM: frame buffer %#llx not mapped\n", (unsigned long long)lc_buf_want);
		return;
	}
	lc_buf_pa = lc_buf_want;
}

/*
 * k177: the path from CAMSV1 to memory as Android has it while its camera runs (device/captures/
 * lapis_camsv_smi_android_2026-12-09.txt): CAM_MAIN's bus protection all released (infracfg 0x10001c1c bits 29-31 clear:
 * k172-k176 left bit 29 set, as the camsys gates were still shut when it was released), larb14 as MediaTek's mtk-smi.c
 * sets it (CMD_THRT_CON 0x24, SW_FLAG 0x40) with Android's OSTDL limits (0x200-0x20c), the cam sub-commons
 * 0x1a006000 (larb14's) and 0x1b203000 (cam_vcore's) with L1LEN, PREULTRA_MASK1 and DCM as Android's.
 */
/*
 * k178: what the display/MM IOMMU (0x1e802000 and its banks 1-4 at +0x1000..0x4000) saw. k177 had the SMI path as
 * Android's and the bus protection released, CAMSV counted a frame written, the buffer stayed untouched: if the IOMMU
 * still translates larb14 (MMU_EN 0 not a bypass here) a translation fault is kept in FAULT_ST1 (0x134), its address
 * in MMU0/1_FAULT_VA (0x13c/0x144, bit 1 = write), INVLD_PA (0x140/0x148), the larb/port in INT_ID (0x150/0x154).
 * Read only. Also larb14's outstanding-command monitors (0x280+port*4).
 */
static vm_offset_t lc_iommu;

static void
iommu_say(const char *when)
{
	if (lc_iommu == 0) {
		lc_iommu = ml_io_map(0x1e802000UL, 0x5000);
		if (lc_iommu == 0) {
			return;
		}
	}
	for (unsigned b = 0; b < 5; b++) {
		vm_offset_t m = lc_iommu + 0x1000u * b;

		printf("LAPIS CAM: IOMMU %s bank %u: pt %#x sta %#x ctrl %#x int_main %#x fault st0 %#x st1 %#x | va0 %#x pa0 %#x "
		    "id0 %#x | va1 %#x pa1 %#x id1 %#x | tbw %#x\n", when, b, lc_rd(m, 0x0), lc_rd(m, 0x8), lc_rd(m, 0x110),
		    lc_rd(m, 0x124), lc_rd(m, 0x130), lc_rd(m, 0x134), lc_rd(m, 0x13c), lc_rd(m, 0x140), lc_rd(m, 0x150),
		    lc_rd(m, 0x144), lc_rd(m, 0x148), lc_rd(m, 0x154), lc_rd(m, 0x138));
	}
	printf("LAPIS CAM: larb14 %s: stat %#x ostd mon %#x %#x %#x %#x dbg_con %#x\n", when, lc_rd(lc_larb, 0x0),
	    lc_rd(lc_larb, 0x280), lc_rd(lc_larb, 0x284), lc_rd(lc_larb, 0x288), lc_rd(lc_larb, 0x28c), lc_rd(lc_larb, 0xf0));
}

static void
smi_say(const char *when, vm_offset_t sub1, vm_offset_t sub0, vm_offset_t disp)
{
	printf("LAPIS CAM: SMI %s: bus prot sta %#x | larb14 stat %#x 0x24 %#x 0x40 %#x ostdl %#x %#x %#x %#x | sub1 %#x %#x %#x %#x "
	    "%#x %#x | sub0 %#x %#x %#x %#x %#x %#x | disp %#x %#x %#x\n", when, lc_rd(lc_ifr, 0xc1c), lc_rd(lc_larb, 0x0),
	    lc_rd(lc_larb, 0x24), lc_rd(lc_larb, 0x40), lc_rd(lc_larb, 0x200), lc_rd(lc_larb, 0x204), lc_rd(lc_larb, 0x208),
	    lc_rd(lc_larb, 0x20c), lc_rd(sub1, 0x100), lc_rd(sub1, 0x228), lc_rd(sub1, 0x230), lc_rd(sub1, 0x234),
	    lc_rd(sub1, 0x244), lc_rd(sub1, 0x300), lc_rd(sub0, 0x100), lc_rd(sub0, 0x228), lc_rd(sub0, 0x230),
	    lc_rd(sub0, 0x234), lc_rd(sub0, 0x244), lc_rd(sub0, 0x300), lc_rd(disp, 0x100), lc_rd(disp, 0x220), lc_rd(disp, 0x300));
}

static void
smi_path(void)
{
	vm_offset_t sub1 = ml_io_map(0x1a006000UL, 0x1000), sub0 = ml_io_map(0x1b203000UL, 0x1000);
	vm_offset_t disp = ml_io_map(0x1e801000UL, 0x1000);

	if (!sub1 || !sub0 || !disp) {
		printf("LAPIS CAM: SMI commons not mapped\n");
		return;
	}
	smi_say("as found", sub1, sub0, disp);
	lc_wr(lc_ifr, 0xc18, (1u << 29) | (1u << 30) | (1u << 31));
	for (unsigned i = 0; i < 100 && (lc_rd(lc_ifr, 0xc1c) & (7u << 29)) != 0; i++) {
		delay(10);
	}
	lc_wr(lc_larb, 0x24, 0x370256);
	lc_wr(lc_larb, 0x40, 1);
	lc_wr(lc_larb, 0x200, 0x202);
	lc_wr(lc_larb, 0x204, 0x909);
	lc_wr(lc_larb, 0x208, 0x2020);
	lc_wr(lc_larb, 0x20c, 0x101);
	lc_wr(sub1, 0x100, 0xa);
	lc_wr(sub1, 0x244, 0x2105);
	lc_wr(sub1, 0x300, 0x4ff);
	lc_wr(sub0, 0x100, 0xa);
	lc_wr(sub0, 0x244, 0x2146);
	lc_wr(sub0, 0x300, 0x4ff);
	smi_say("set", sub1, sub0, disp);
}

/*
 * k179: k178's IOMMU had PT_BASE 0xc0000007 (a table at 0xc0000000, set up before iOS: where k176-k178 put the frame
 * buffer and filled it with 0x5a) and no fault: if larb14 is translated after all (MMU_EN 0 being no bypass), the
 * frame went where those 0x5a5a5a5a "sections" pointed. So the buffer moves to 0xcc000000, the table is read (its
 * entries that are set), and the 1 MB sections of the buffer's addresses, if unused, are made 1:1 (IOVA = PA, as
 * Linux's v7s does for MediaTek: section, nG, S, TEX 1, NS; NO_PERMS) and the IOMMU's TLB flushed. Other entries
 * (the display's, if any) are not touched.
 */
/*
 * k183: k182 (larb14 ports through the IOMMU) latched the first fault: VA 0xcc000012 (the buffer, a write) on MMU1 with
 * translation + invalid-PA faults. PT_BASE 0xc0000007 is ttbr = pa | pa[34:32] (v7s, MTK TTBR_EXT), i.e. a table at
 * 0x7_c0000000, where there is no RAM (k182 also found 0xc0000000 full of Android's left-over code: never a table).
 * So the IOMMU gets its own level-1 table (34-bit IOVA: 16384 entries, 64 KB) at LC_PT_PA in low RAM iOS does not use,
 * zeroed but for the 1 MB sections of the buffer (1:1, as Linux's v7s writes them for MediaTek), PT_BASE pointed at it
 * and the TLB flushed; sv_finish() puts the old PT_BASE back.
 */
#define LC_PT_PA 0xcb000000UL
/*
 * k189: k183/k188 wrote PT_BASE 0xcb000000 and read 0x7bf00000, and the IOMMU then walked the table written at
 * 0xcb000000 without a fault: what iOS calls 0xcb000000 is 0x7bf00000 to the bus (a stage 2 under iOS, the
 * register write translated). So every DMA address iOS hands out is "iOS address - LC_IPA_OFF" (one sample: assumed
 * to hold for the buffer's 2 MB next to it). All earlier frames went to the bus's 0xc0000000/0xcc000000.
 */
#define LC_IPA_OFF 0ULL
/*
 * k190: wrong: Android's reserved-memory has mediatek,platform_mtksmmu_protpgd at 0x7be00000-0x7e000000 and
 * mediatek,gz (GenieZone, 0x3_3e000000): a PT_BASE write is caught by the secure side, which points the IOMMU at its
 * own protected table (0x7bf00000) filled from ours. k189's entries (0x7cf00000) fell inside that protected region
 * (invalid-PA fault); k187 crashed with junk in our table, k188 restoring the junk PT_BASE. Back to 1:1 entries.
 */
static uint32_t lc_pt_old;

/*
 * k191: the MM IOMMU is GenieZone's "hyp-mmu type 2" (mtk_iommu.c, IOMMU_SEC_EN): Linux writes its own v7s table and
 * after every map calls SMC HYP_PMM_HYPMMU_TYPE2_INV(start, end, tab_id) so the hypervisor copies that range into
 * the protected table the IOMMU really walks (0x7bf00000). k190 never asked: fault on 0xcc000000.
 */
static uint64_t
lc_smc(uint64_t fn, uint64_t a1, uint64_t a2, uint64_t a3)
{
	register uint64_t x0 __asm__("x0") = fn;
	register uint64_t x1 __asm__("x1") = a1;
	register uint64_t x2 __asm__("x2") = a2;
	register uint64_t x3 __asm__("x3") = a3;
	register uint64_t x4 __asm__("x4") = 0;
	register uint64_t x5 __asm__("x5") = 0;
	register uint64_t x6 __asm__("x6") = 0;
	register uint64_t x7 __asm__("x7") = 0;
	__asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3),
	    "+r"(x4), "+r"(x5), "+r"(x6), "+r"(x7) : :
	    "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
	return x0;
}

#define LC_HYP_TYPE2_EN   0xbb00ffa4ULL
#define LC_HYP_IOVA2PHYS  0xbb00ffa6ULL
#define LC_HYP_TYPE2_INV  0xbb00ffa7ULL
#define LC_TLB_ADDR(a)    ((uint32_t)((a) & 0xfffff000ULL) | (uint32_t)((a) >> 32))

static void
hyp_sync(void)
{
	uint64_t en, r, inv;
	uint64_t sa = lc_buf_pa, ea = lc_buf_pa + lc_buf_size - 1;

	en = lc_smc(LC_HYP_TYPE2_EN, 0, 0, 0);
	printf("LAPIS CAM: hyp-mmu type2 enabled? %#llx\n", (unsigned long long)en);
	r = lc_smc(LC_HYP_IOVA2PHYS, (uint32_t)sa, (uint32_t)(sa >> 32), 0);
	printf("LAPIS CAM: hyp iova_to_phys(%#llx) before: ns %#x prot %#x\n", (unsigned long long)sa, (uint32_t)r,
	    (uint32_t)(r >> 32));
	inv = lc_smc(LC_HYP_TYPE2_INV, LC_TLB_ADDR(sa), LC_TLB_ADDR(ea), 0 /* MM_TABLE */);
	r = lc_smc(LC_HYP_IOVA2PHYS, (uint32_t)sa, (uint32_t)(sa >> 32), 0);
	printf("LAPIS CAM: hyp type2_inv %#x..%#x -> %#llx; iova_to_phys after: ns %#x prot %#x\n", LC_TLB_ADDR(sa),
	    LC_TLB_ADDR(ea), (unsigned long long)inv, (uint32_t)r, (uint32_t)(r >> 32));
	lc_wr(lc_iommu, 0x2c, 3);
	lc_wr(lc_iommu, 0x20, 2);
	hakios_barrier();
}

static void
iommu_identity(void)
{
	/*
	 * k188: k187 died at once on writing PT_BASE (0xcb000000) with whatever 0xcb000000 held; k183 wrote the same
	 * value after zeroing a table there and survived (read back 0x7bf00000, streamed 1.7 s+). So k183's steps again,
	 * every line flushed: the table first (zeroed, the buffer's sections 1:1), then PT_BASE, then the stream.
	 */
	vm_offset_t pt;

	if (lc_iommu == 0 && (lc_iommu = ml_io_map(0x1e802000UL, 0x5000)) == 0) {
		return;
	}
	pt = ml_io_map_unmappable(LC_PT_PA, 0x10000, VM_WIMG_WCOMB);
	if (pt == 0) {
		printf("LAPIS CAM: IOMMU table not mapped\n");
		return;
	}
	for (uint32_t i = 0; i < 0x4000; i++) {
		((volatile uint32_t *)pt)[i] = 0;
	}
	for (uint64_t a = lc_buf_pa & ~0xfffffULL; a < lc_buf_pa + lc_buf_size; a += 0x100000) {
		volatile uint32_t *e = &((volatile uint32_t *)pt)[a >> 20];

		*e = (uint32_t)(a - LC_IPA_OFF) | (1u << 19) | (1u << 17) | (1u << 16) | (1u << 12) | 0x2u;
		printf("LAPIS CAM: IOMMU table [%#llx] = %#x\n", (unsigned long long)(a >> 20), *e);
	}
	hakios_barrier();
	lc_pt_old = lc_rd(lc_iommu, 0x0);
	printf("LAPIS CAM: IOMMU PT_BASE as found %#x: writing %#x\n", lc_pt_old, (uint32_t)LC_PT_PA);
	lc_wr(lc_iommu, 0x0, (uint32_t)LC_PT_PA);
	printf("LAPIS CAM: IOMMU PT_BASE now %#x\n", lc_rd(lc_iommu, 0x0));
	lc_wr(lc_iommu, 0x2c, 3);               /* INV_SEL: both MMUs */
	lc_wr(lc_iommu, 0x20, 2);               /* F_ALL_INVLD */
	lc_wr(lc_iommu, 0x120, 0x63);
	lc_wr(lc_iommu, 0x124, 0x1fff);
	printf("LAPIS CAM: IOMMU flushed; int ctl %#x main %#x\n", lc_rd(lc_iommu, 0x120), lc_rd(lc_iommu, 0x124));
	hakios_barrier();
	hyp_sync();
}

static bool
sv_setup(void)
{
	unsigned bits = lc_dt == 0x2b ? 10u : 14u;
	uint32_t tags = 1u << LC_SV_TAG;

	lc_sv = ml_io_map(LC_SV_PA, 0x9000);
	lc_svdma = ml_io_map(LC_SVDMA_PA, 0x9000);
	lc_svscq = ml_io_map(LC_SVSCQ_PA, 0x9000);
	lc_larb = ml_io_map(LC_LARB14_PA, 0x1000);
	lc_camv = ml_io_map(LC_CAMV_PA, 0x1000);
	if (!lc_sv || !lc_svdma || !lc_svscq || !lc_larb || !lc_camv) {
		printf("LAPIS CAM: CAMSV not mapped\n");
		lc_sv = 0;
		return false;
	}
	printf("LAPIS CAM: cam_vcore 0x2c %#x; camsys_main gates %#x %#x; larb14 ports 0-1 %#x %#x\n", lc_rd(lc_camv, 0x2c),
	    lc_rd(lc_cam, 0x0), lc_rd(lc_cam, 0x4c), lc_rd(lc_larb, 0x380), lc_rd(lc_larb, 0x384));
	lc_wr(lc_camv, 0x2c, lc_rd(lc_camv, 0x2c) | 3u);
	/* k182: k181's larb monitor saw the whole frame (1376256 bytes) leave port 1 with the IOMMU bypassed, yet none of it
	 * landed: try the IOMMU as Android uses it (MMU_EN, bank 0) through the 1:1 entries iommu_identity() writes. */
	/* k184: k183 (IOMMU on, own table) crashed iOS after 1.7 s of streaming: back to the bypass k181 ran safely */
	lc_wr(lc_larb, 0x380, (lc_rd(lc_larb, 0x380) & ~0x7u) | 1u);   /* k188: through the IOMMU again (as k183) */
	lc_wr(lc_larb, 0x384, (lc_rd(lc_larb, 0x384) & ~0x7u) | 1u);
	printf("LAPIS CAM: now cam_vcore 0x2c %#x; larb14 ports 0-1 %#x %#x (1 = IOMMU bank 0)\n", lc_rd(lc_camv, 0x2c),
	    lc_rd(lc_larb, 0x380), lc_rd(lc_larb, 0x384));
	smi_path();

	sv_reserve();
	if (lc_buf != 0) {
		iommu_identity();
	}
	if (lc_buf == 0) {
		printf("LAPIS CAM: no frame buffer below 4 GB: CAMSV not started\n");
		lc_sv = 0;
		return false;
	}
	for (uint32_t i = 0; i < lc_buf_size / 4u; i++) {
		((volatile uint32_t *)lc_buf)[i] = LC_SV_FILL;
	}
	hakios_barrier();
	printf("LAPIS CAM: frame buffer %u bytes at %#llx (stride %u, %ux%u at %u,%u, RAW%u)\n", lc_buf_size,
	    (unsigned long long)lc_buf_pa, lc_stride, LC_SV_W, LC_SV_H, LC_SV_X, LC_SV_Y, bits);

	sv_say("as found");
	/* k181: camsys_main HALT1-4/13_EN as mtk_cam-raw.c (mt6878) sets them (Android had them; iOS 0) */
	lc_wr(lc_cam, 0xc4, 0x6);
	lc_wr(lc_cam, 0xc8, 0x6);
	lc_wr(lc_cam, 0xcc, 0xc0a);
	lc_wr(lc_cam, 0xd0, 0xc0a);
	lc_wr(lc_cam, 0xd4, 0x2860);
	lc_wr(lc_cam, 0xd8, 0x3);
	lc_wr(lc_cam, 0xdc, 0x2860);
	lc_wr(lc_cam, 0xe0, 0x3);
	lc_wr(lc_cam, 0xf4, 0xf0);
	/* k181: larb14's monitor on port 1 (CAMSV1's WDMA): does a write request reach the larb at all? */
	lc_wr(lc_larb, 0x400, 0);
	lc_wr(lc_larb, 0x404, 1);
	lc_wr(lc_larb, 0x404, 0);
	lc_wr(lc_larb, 0x408, 1);
	lc_wr(lc_larb, 0x40c, 0);
	lc_wr(lc_larb, 0x400, 1);
	sv_reset();
	/* DMATOP: Android's thresholds (img and len; img2/len2 were 0) */
	lc_wr(lc_svdma, 0x0, 0x10ce0067);
	lc_wr(lc_svdma, 0x4, 0x10ce0067);
	lc_wr(lc_svdma, 0x8, 0x819d0135);
	lc_wr(lc_svdma, 0xc, 0x80670000);
	lc_wr(lc_svdma, 0x10, 0x10020001);
	lc_wr(lc_svdma, 0x14, 0x10020001);
	lc_wr(lc_svdma, 0x18, 0x800a0007);
	lc_wr(lc_svdma, 0x1c, 0x80010000);
	lc_wr(lc_svdma, 0xc00, 0xfff);
	lc_wr(lc_svdma, 0xc04, 0xfff);
	lc_wr(lc_svdma, 0xc80, 0xfff);
	lc_wr(lc_svdma, 0xc84, 0xfff);
	/* central, as Android's */
	lc_wr(lc_sv, 0x140, 0);
	lc_wr(lc_sv, 0x148, 0);
	lc_wr(lc_sv, 0x14c, 0);
	lc_wr(lc_sv, 0x170, 0x20);              /* ERR_CTL: GRAB_ERR_EN */
	lc_wr(lc_sv, 0x18c, 0x101);             /* TIME_STAMP_CTL */
	lc_wr(lc_sv, 0x1b0, 2);
	lc_wr(lc_sv, 0x1b4, 1u << 30);          /* MODULE_DB: CAM_DB_EN */
	lc_wr(lc_sv, 0x1b8, tags);              /* GROUP_TAG0 */
	lc_wr(lc_sv, 0x1bc, 0);                 /* k181: GROUP_TAG1-3 0 as Android's (reset: 2/4/8, tag 2 in group 2 too) */
	lc_wr(lc_sv, 0x1c0, 0);
	lc_wr(lc_sv, 0x1c4, 0);
	lc_wr(lc_sv, 0x36c, 0x11111111);        /* k181: as Android's */
	lc_wr(lc_sv, 0x1c8, tags);              /* LAST_TAG */
	lc_wr(lc_sv, 0x1cc, tags);              /* FIRST_TAG */
	lc_wr(lc_sv, 0x40, tags);               /* DMA_EN_IMG */
	lc_wr(lc_sv, 0x44, tags);
	lc_wr(lc_sv, 0x80, tags);
	lc_wr(lc_sv, 0x344, 0xf0000);           /* DONE/ERR/SOF status enables */
	lc_wr(lc_sv, 0x34c, 0x1c001);
	lc_wr(lc_sv, 0x35c, 0x400);
	/* the tag */
	lc_wr(lc_sv, sv_tag(0x540), 1u << 8);   /* FBC_RESET */
	lc_wr(lc_sv, sv_tag(0x540), 0);
	lc_wr(lc_sv, sv_tag(0x548), ((LC_SV_W + LC_SV_X) << 16) | LC_SV_X);
	lc_wr(lc_sv, sv_tag(0x54c), ((LC_SV_H + LC_SV_Y) << 16) | LC_SV_Y);
	lc_wr(lc_sv, sv_tag(0x554), lc_dt == 0x2b ? 1u : 4u);
	lc_wr(lc_sv, sv_tag(0x55c), 1);
	lc_wr(lc_svdma, sv_tag(0x200), (uint32_t)lc_buf_pa);
	lc_wr(lc_svdma, sv_tag(0x204), (uint32_t)(lc_buf_pa >> 32));
	lc_wr(lc_svdma, sv_tag(0x210), (lc_stride << 16) | 0x10u);
	lc_wr(lc_svdma, sv_tag(0x218), 0);      /* k180: 0 for Android's streaming tag (0xff00 for the others) */
	lc_wr(lc_svdma, 0x98, 0x22);            /* k180: DMATOP words Android had (meaning unknown) */
	lc_wr(lc_svdma, 0x9c, 0x4b004b0);
	lc_wr(lc_svdma, 0xa8, 0x3c003c);
	lc_wr(lc_svdma, 0xac, 0x4a);
	lc_wr(lc_svdma, 0xb0, 0x180018);
	lc_wr(lc_sv, sv_tag(0x540), 1u << 15);                  /* FBC_EN */
	/* k193: no buffer yet (k191/k192's one write was the stream's very first frame, banded): RCNT_INC in sv_arm() */
	/* load the double buffer, then on */
	lc_wr(lc_sv, 0x1b4, 0);
	lc_wr(lc_sv, 0x1b4, 1u << 30);
	lc_wr(lc_sv, 0x140, 1);                 /* CMOS_EN */
	lc_wr(lc_sv, 0x148, 1);                 /* VFDATA_EN */
	sv_say("set");
	iommu_say("before");
	return true;
}

/*
 * k180: the regions tools/lapis_android_camsv_dump.sh read on Android while its camera ran (2026-12-08), read here the
 * same way while the sensor streams, nonzero words only, to be compared with Android's offline.
 */
__attribute__((unused)) static void
sv_dump(void)
{
	static const struct { uint32_t pa, words; } r[] = {
		{ 0x1a108000, 480 }, { 0x1a118000, 256 }, { 0x1a128000, 128 }, { 0x1a128500, 48 }, { 0x1a000000, 64 },
	};

	for (unsigned k = 0; k < sizeof(r) / sizeof(r[0]); k++) {
		vm_offset_t b = r[k].pa >= 0x1a128000 ? lc_svscq + (r[k].pa - 0x1a120000) :
		    r[k].pa >= 0x1a118000 ? lc_svdma + (r[k].pa - 0x1a110000) :
		    r[k].pa >= 0x1a108000 ? lc_sv + (r[k].pa - 0x1a100000) : lc_cam;
		char line[200];
		unsigned n = 0, len = 0;

		for (uint32_t w = 0; w < r[k].words; w++) {
			uint32_t v = lc_rd(b, w * 4u);

			if (v == 0) {
				continue;
			}
			len += (unsigned)snprintf(line + len, sizeof(line) - len, " %x=%x", r[k].pa + w * 4u, v);
			if (++n % 6 == 0) {
				printf("LAPIS CAM: R%s\n", line);
				len = 0;
			}
		}
		if (len != 0) {
			printf("LAPIS CAM: R%s\n", line);
		}
	}
}

/*
 * k193: FBC1 of k192 read RCNT 1, WCNT 1, DROP_CNT 80: CAMSV wrote one frame (the stream's first, cut into shifted
 * bands) and dropped every later one for want of a buffer. Now the buffer is given (RCNT_INC) only once the sensor has
 * streamed for a while, so the one frame written is a settled one.
 */
static void
sv_arm(void)
{
	lc_wr(lc_sv, sv_tag(0x540), (1u << 15) | (1u << 7));    /* FBC_EN + RCNT_INC: one buffer */
	printf("LAPIS CAM: buffer given (RCNT_INC): fbc %#x/%#x\n", lc_rd(lc_sv, sv_tag(0x540)), lc_rd(lc_sv, sv_tag(0x544)));
}

static void
sv_watch(unsigned i)
{
	vm_offset_t in = lc_sv + LC_SV_INNER;

	printf("LAPIS CAM: sv %u ms: buf[0] %#x fbc %#x inner %#x/%#x | done %#x err %#x sof %#x chan %#x | frmsize %#x vf_st %#x seq %#x | "
	    "dma dbg %#x\n", i * 100, *(volatile uint32_t *)lc_buf, lc_rd(lc_sv, sv_tag(0x544)), lc_rd(in, sv_tag(0x540)), lc_rd(in, sv_tag(0x544)),
	    lc_rd(lc_sv, 0x348), lc_rd(lc_sv, 0x350), lc_rd(lc_sv, 0x360), lc_rd(lc_sv, 0x370), lc_rd(lc_sv, 0x188),
	    lc_rd(in, sv_tag(0x550)), lc_rd(in, 0x68), lc_rd(lc_svdma, 0x94));
}

/*
 * k192: the frame out, through the sweetlog (the only area iOS writes): unpacked (MediaTek packs pixels LSB first, bits
 * each), as 16-bit little-endian values in base64 lines "LAPIS IMG <part> <line> <data>": part A = the whole grab
 * window binned 8x (the 2x2 Bayer cell at each 8x8 block's corner, 128x96 cells), part B = its centre 256x192 1:1.
 * Paced: the log is flushed every 16 lines so its buffer never overflows. tools/lapis_cam_frame.py rebuilds both.
 */
static uint32_t
sv_pixel(const volatile uint8_t *b, unsigned bits, unsigned x, unsigned y)
{
	uint32_t bit = x * bits, at = y * lc_stride + bit / 8u, v = 0;

	for (unsigned k = 0; k < 3; k++) {
		v |= (uint32_t)b[at + k] << (8 * k);
	}
	return (v >> (bit % 8u)) & ((1u << bits) - 1u);
}

static void
sv_send_part(char part, const uint16_t *v, unsigned count, unsigned w, unsigned h, unsigned bits)
{
	static const char tb[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	const uint8_t *d = (const uint8_t *)v;
	unsigned len = count * 2u, line = 0;
	char out[200];

	(printf)("LAPIS IMG %c begin %u %u bits %u bytes %u\n", part, w, h, bits, len);
	for (unsigned at = 0; at < len; at += 144, line++) {
		unsigned n = len - at > 144 ? 144 : len - at, o = 0;

		for (unsigned i = 0; i < n; i += 3) {
			uint32_t t = (uint32_t)d[at + i] << 16 | (i + 1 < n ? (uint32_t)d[at + i + 1] << 8 : 0) |
			    (i + 2 < n ? d[at + i + 2] : 0);

			out[o++] = tb[(t >> 18) & 63];
			out[o++] = tb[(t >> 12) & 63];
			out[o++] = i + 1 < n ? tb[(t >> 6) & 63] : '=';
			out[o++] = i + 2 < n ? tb[t & 63] : '=';
		}
		out[o] = 0;
		(printf)("LAPIS IMG %c %u %s\n", part, line, out);
		if (line % 16 == 15) {
			lapis_log_flush_now();
		}
	}
	(printf)("LAPIS IMG %c end %u lines\n", part, line);
	lapis_log_flush_now();
}

static void
sv_send_binned(char part)
{
	const volatile uint8_t *b = (const volatile uint8_t *)lc_buf;
	unsigned bits = lc_dt == 0x2b ? 10u : 14u;
	const unsigned aw = LC_SV_W / 8u * 2u, ah = LC_SV_H / 8u * 2u;
	uint16_t *v = kalloc_data(aw * ah * 2u, Z_WAITOK);

	if (v == NULL) {
		return;
	}
	for (unsigned y = 0; y < ah; y++) {
		for (unsigned x = 0; x < aw; x++) {
			v[y * aw + x] = (uint16_t)sv_pixel(b, bits, (x / 2u) * 8u + (x & 1u), (y / 2u) * 8u + (y & 1u));
		}
	}
	sv_send_part(part, v, aw * ah, aw, ah, bits);
	kfree_data(v, aw * ah * 2u);
}

static void
sv_send_image(void)
{
	const volatile uint8_t *b = (const volatile uint8_t *)lc_buf;
	unsigned bits = lc_dt == 0x2b ? 10u : 14u;
	const unsigned aw = LC_SV_W / 8u * 2u, ah = LC_SV_H / 8u * 2u, bw = 256u, bh = 192u;
	unsigned bx = (LC_SV_W - bw) / 2u, by = (LC_SV_H - bh) / 2u;
	uint16_t *v = kalloc_data(bw * bh * 2u, Z_WAITOK);

	if (v == NULL) {
		return;
	}
	for (unsigned y = 0; y < ah; y++) {
		for (unsigned x = 0; x < aw; x++) {
			v[y * aw + x] = (uint16_t)sv_pixel(b, bits, (x / 2u) * 8u + (x & 1u), (y / 2u) * 8u + (y & 1u));
		}
	}
	sv_send_part('A', v, aw * ah, aw, ah, bits);
	for (unsigned y = 0; y < bh; y++) {
		for (unsigned x = 0; x < bw; x++) {
			v[y * bw + x] = (uint16_t)sv_pixel(b, bits, bx + x, by + y);
		}
	}
	sv_send_part('B', v, bw * bh, bw, bh, bits);
	kfree_data(v, bw * bh * 2u);
}

static void
sv_finish(void)
{
	const volatile uint32_t *w = (const volatile uint32_t *)lc_buf;
	uint32_t n = lc_stride * LC_SV_H / 4u, changed = 0, first = ~0u, last = 0;
	uint64_t sum = 0;

	lc_wr(lc_sv, 0x148, 0);                 /* VFDATA_EN off, then CMOS_EN */
	lc_wr(lc_sv, 0x140, 1u << 11);          /* TG_MODE_OFF */
	lc_sleep_ms(50);
	lc_wr(lc_sv, 0x140, 0);
	lc_wr(lc_sv, 0x40, 0);
	sv_say("stopped");
	if (false && lc_iommu != 0 && lc_pt_old != 0) {   /* k189: k188 died putting the junk PT_BASE back: left as ours */
		lc_wr(lc_iommu, 0x0, lc_pt_old);
		lc_wr(lc_iommu, 0x2c, 3);
		lc_wr(lc_iommu, 0x20, 2);
	}
	lc_wr(lc_larb, 0x400, 0);
	printf("LAPIS CAM: larb14 port 1 monitor: act %u req %u beat %u byte %u cp %u dp %u ostd %u (port %#x con %#x)\n",
	    lc_rd(lc_larb, 0x410), lc_rd(lc_larb, 0x414), lc_rd(lc_larb, 0x418), lc_rd(lc_larb, 0x41c), lc_rd(lc_larb, 0x420),
	    lc_rd(lc_larb, 0x424), lc_rd(lc_larb, 0x428), lc_rd(lc_larb, 0x408), lc_rd(lc_larb, 0x40c));
	iommu_say("after");
	hakios_barrier();
	for (uint32_t i = 0; i < n; i++) {
		uint32_t v = w[i];

		if (v != LC_SV_FILL) {
			changed++;
			if (first == ~0u) {
				first = i * 4u;
			}
			last = i * 4u;
		}
		sum += (v & 0xff) + ((v >> 8) & 0xff) + ((v >> 16) & 0xff) + (v >> 24);
	}
	printf("LAPIS CAM: FRAME: %u of %u words written (first at byte %u, last at %u), mean byte %llu\n", changed, n,
	    first == ~0u ? 0 : first, last, (unsigned long long)(sum / ((uint64_t)n * 4u)));
	for (unsigned r = 0; r < 3; r++) {
		uint32_t row = r * (LC_SV_H / 2u - 1u), o = row * lc_stride / 4u;

		printf("LAPIS CAM: FRAME row %u: %08x %08x %08x %08x %08x %08x %08x %08x\n", row, w[o], w[o + 1], w[o + 2],
		    w[o + 3], w[o + 4], w[o + 5], w[o + 6], w[o + 7]);
	}
	if (changed != 0) {
		sv_send_image();
	}
}

/*
 * k194: exposure. Android's last writes before stream on (the trace): group hold 0x0104, coarse integration time
 * 0x0202 = 0x0784 lines (of a frame 0x0340 = 0x190a lines long), analog gain 0x0204 = 0x0090, digital 0x020e = 0x0100,
 * on page 0xfcfc = 0x4000 (still selected). k193's ceiling came out ~6% of full scale: sensor_exposure() sets both
 * in one group hold; the sweep below writes four frames out (parts C-F), and /dev/hakios-camera (lapiscam=6) sets them
 * by ioctl.
 */
#define LC_EXP_MAX          (0x190au - 32u)  /* the frame (0x190a lines) less the margin */
static uint32_t lc_exp = 0x784, lc_gain = 0x90;

static bool
sensor_exposure(uint32_t exp, uint32_t gain)
{
	uint8_t hold[] = { 0x01, 0x04, 0x01 }, release[] = { 0x01, 0x04, 0x00 };
	uint8_t e[] = { 0x02, 0x02, 0, 0 }, g[] = { 0x02, 0x04, 0, 0 };
	bool ok;

	exp = exp < 8 ? 8 : exp > LC_EXP_MAX ? LC_EXP_MAX : exp;
	gain = gain < 0x20 ? 0x20 : gain > 0x800 ? 0x800 : gain;
	e[2] = (uint8_t)(exp >> 8);
	e[3] = (uint8_t)exp;
	g[2] = (uint8_t)(gain >> 8);
	g[3] = (uint8_t)gain;
	ok = i2_write_buf(lc_i2c8, LC_SENSOR_ADDR, hold, sizeof(hold));
	ok = i2_write_buf(lc_i2c8, LC_SENSOR_ADDR, e, sizeof(e)) && ok;
	ok = i2_write_buf(lc_i2c8, LC_SENSOR_ADDR, g, sizeof(g)) && ok;
	ok = i2_write_buf(lc_i2c8, LC_SENSOR_ADDR, release, sizeof(release)) && ok;
	if (ok) {
		lc_exp = exp;
		lc_gain = gain;
	}
	return ok;
}

/* one frame into the buffer: a buffer given (RCNT_INC), then WCNT (FBC1 bits 8-15) watched until it moves */
static bool
sv_grab(unsigned timeout_ms)
{
	uint32_t w0 = (lc_rd(lc_sv, sv_tag(0x544)) >> 8) & 0xff;

	lc_wr(lc_sv, sv_tag(0x540), (1u << 15) | (1u << 7));
	for (unsigned t = 0; t < timeout_ms; t += 5) {
		if (((lc_rd(lc_sv, sv_tag(0x544)) >> 8) & 0xff) != w0) {
			hakios_barrier();
			return true;
		}
		lc_sleep_ms(5);
	}
	return false;
}

static void
sv_sweep(void)
{
	static const uint32_t set[][2] = { { 0x784, 0x90 }, { 0x1800, 0x90 }, { 0x1800, 0x120 }, { 0x1800, 0x240 } };

	for (unsigned k = 0; k < sizeof(set) / sizeof(set[0]); k++) {
		bool wrote = sensor_exposure(set[k][0], set[k][1]);
		bool got;

		lc_sleep_ms(300);
		got = sv_grab(500);
		printf("LAPIS CAM: sweep %c: exposure %#x lines, analog gain %#x (written %d), frame %s; fbc %#x\n", 'C' + k,
		    lc_exp, lc_gain, wrote, got ? "taken" : "NOT taken", lc_rd(lc_sv, sv_tag(0x544)));
		if (got) {
			sv_send_binned((char)('C' + k));
		}
	}
}

/*
 * /dev/hakios-camera (lapiscam=6), as hakios's camera (sys/board/camera.h, "RWFRAME1") so that its cameracaptured
 * side (libhakios-capture: its own ISP, auto-exposure and white balance) gives the frames to iOS's camera. k194's
 * node came 45 s into the boot: cameracaptured had already looked for it and left the camera to Apple. k195: the node
 * is made at init; until the sensor streams, a read waits a second and says EAGAIN (which it does not count as a
 * failure). A read of a header's size gets the header; one of a frame's, a new frame: CAMSV's RAW14 (packed, LSB
 * first) made into MIPI RAW10 (format 1, four pixels in five bytes), black 1024 >> 4 = 64. write(): commands;
 * HAKIOS_CAMERA_EXPOSURE sets the exposure and gain (the frame's length stays the mode's), the rest are taken and do
 * nothing (one sensor, no focus motor yet).
 */
#define LC_LINE_NS          4100u       /* ~38 frames a second (the frame counter: 19 every 500 ms) of 0x190a lines */
#define LC_FRAME_LINES      0x190au
#define LC_MARGIN           32u
/*
 * k203: the lens's motor (the VCM driver at I2C8 0x0c, Android's main_vcm, "slave_addr: 0x18"), as Android drives it
 * (device/captures/lapis_camera_i2c8_trace_2026-12-08.txt): AFVDD = MT6369 (SPMI 5) VIBR at 2.8 V (mt6369-regulator.ko:
 * enable 0x1bc1 bit 0, voltage 0x1d99 bits 0-3, index 9 = 2.8 V), then 02=02 06=40 07=7c 02=00 10=01, and a position
 * of 10 bits as 03 = high, 04 = low. The module's calibration (CAM_CAL): infinity 310, macro 702. hakios's FOCUS is
 * the same scale (0 furthest .. 1023), and its contrast autofocus runs once the header's focus is a position.
 */
#define LC_VCM_ADDR         0x0c
#define LC_VCM_START        400u        /* (about a metre: Android's search settled 400-490 on a desk) */
static uint32_t lc_focus = HAKIOS_CAMERA_NO_FOCUS;

static bool
vcm_pos(uint32_t p)
{
	if (p > 1023u) {
		p = 1023u;
	}
	if (!i2_write8(lc_i2c8, LC_VCM_ADDR, 0x03, (uint8_t)(p >> 8)) || !i2_write8(lc_i2c8, LC_VCM_ADDR, 0x04, (uint8_t)(p & 0xff))) {
		return false;
	}
	lc_focus = p;
	return true;
}

static void
vcm_on(void)
{
	static const uint8_t init[][2] = { { 0x02, 0x02 }, { 0x06, 0x40 }, { 0x07, 0x7c }, { 0x02, 0x00 }, { 0x10, 0x01 } };
	int en = lc_pmic_rd(5, 0x1bc1), sel = lc_pmic_rd(5, 0x1d99);

	printf("LAPIS CAM: AFVDD (MT6369 VIBR) as found: enable %#x, voltage %#x\n", en, sel);
	if (en < 0 || sel < 0) {
		printf("LAPIS CAM: AFVDD: MT6369 does not answer: no focus\n");
		return;
	}
	if (!lc_pmic_wr(5, 0x1d99, (uint8_t)((sel & 0xf0) | 9)) || (!(en & 1) && !lc_pmic_wr(5, 0x1bc1, (uint8_t)(en | 1)))) {
		printf("LAPIS CAM: AFVDD not switched on: no focus\n");
		return;
	}
	lc_sleep_ms(3);
	printf("LAPIS CAM: AFVDD now: enable %#x, voltage %#x\n", lc_pmic_rd(5, 0x1bc1), lc_pmic_rd(5, 0x1d99));
	for (unsigned i = 0; i < sizeof(init) / sizeof(init[0]); i++) {
		if (!i2_write8(lc_i2c8, LC_VCM_ADDR, init[i][0], init[i][1])) {
			printf("LAPIS CAM: VCM: no answer at %#x (write %u): no focus\n", LC_VCM_ADDR, i);
			return;
		}
		lc_sleep_ms(1);
	}
	if (!vcm_pos(LC_VCM_START)) {
		printf("LAPIS CAM: VCM: position not written: no focus\n");
		return;
	}
	printf("LAPIS CAM: VCM on, lens at %u (infinity 310, macro 702)\n", lc_focus);
}

/* k201: what /dev/hakios-camera gives: the whole sensor binned 2x2 (each colour's four pixels averaged) */
#define LC_OUT_W            (LC_SV_W / 2u)
#define LC_OUT_H            (LC_SV_H / 2u)
#define LC_R10_STRIDE       (LC_OUT_W / 4u * 5u)
static volatile uint32_t lc_live, lc_busy;
static uint64_t lc_seq;
static uint8_t *lc_r10;

static bool
lc_take(unsigned ms)
{
	for (unsigned t = 0; __atomic_exchange_n(&lc_busy, 1u, __ATOMIC_ACQ_REL); t += 2) {
		if (t >= ms) {
			return false;
		}
		lc_sleep_ms(2);
	}
	return true;
}

static void
lc_give(void)
{
	__atomic_store_n(&lc_busy, 0u, __ATOMIC_RELEASE);
}

static void
cam_header(struct hakios_camera_frame *h)
{
	bzero(h, sizeof(*h));
	memcpy(h->magic, HAKIOS_CAMERA_MAGIC, 8);
	h->header_bytes = sizeof(*h);
	h->width = LC_OUT_W;
	h->height = LC_OUT_H;
	h->stride = LC_R10_STRIDE;
	h->format = 1;
	h->bayer = 2;                           /* GBRG */
	h->black = 64;
	h->sequence = lc_seq;
	h->time = mach_absolute_time();
	h->exposure_lines = lc_exp;
	h->line_ns = LC_LINE_NS;
	h->gain = lc_gain;
	h->gain_unity = 0x20;
	h->gain_max = 0x400;
	h->frame_lines = h->frame_lines_min = h->frame_lines_max = LC_FRAME_LINES;
	h->margin = LC_MARGIN;
	h->sensor = 0;
	h->focus = lc_focus;
	memcpy(h->chip, "S5KHPE", 7);
	h->darwin_back = 0;
	h->darwin_front = HAKIOS_CAMERA_NONE;
}

/*
 * k201: the frame CAMSV wrote (the whole 4080x3060, RAW14: 4 pixels in 7 bytes, LSB first) binned 2x2 into lc_r10 as
 * MIPI RAW10, 2040x1530: each output 2x2 Bayer cell is a 4x4 block's, each of its pixels the average of that block's
 * four of its colour (so GBRG stays GBRG, and the black level 1024 >> 4 = 64). The buffer is uncached: each line is
 * copied in 64-bit loads to a cached copy, then unpacked from there.
 */
/*
 * k202: k201 took ~130 ms a frame reading the write-combining (uncached) buffer: ~7 frames a second, and the Camera
 * app's shutter never fired. The buffer is mapped a second time cacheable (lc_buf_c), only ever read, and cleaned +
 * invalidated (FlushPoC_DcacheRegion, nothing dirty in it) before each frame is read, after CAMSV wrote it.
 */
extern void FlushPoC_DcacheRegion(vm_offset_t va, size_t length);
static vm_offset_t lc_buf_c;

static uint64_t lc_line_raw[2][(LC_SV_W * 14u / 8u + 63u) / 8u];
static uint16_t lc_line_px[2][LC_SV_W];
static uint64_t lc_conv_ns, lc_conv_count;

static void
cam_line(unsigned y, unsigned k)
{
	const volatile uint64_t *src = (const volatile uint64_t *)((lc_buf_c != 0 ? lc_buf_c : lc_buf) + (size_t)y * lc_stride);
	const uint8_t *l = (const uint8_t *)lc_line_raw[k];
	uint16_t *px = lc_line_px[k];
	unsigned words = (LC_SV_W * 14u / 8u + 7u) / 8u;

	for (unsigned i = 0; i < words; i++) {
		lc_line_raw[k][i] = src[i];
	}
	for (unsigned x = 0; x < LC_SV_W; x += 4, l += 7) {
		uint64_t w = 0;

		for (unsigned i = 0; i < 7; i++) {
			w |= (uint64_t)l[i] << (8 * i);
		}
		px[x] = (uint16_t)(w & 0x3fff);
		px[x + 1] = (uint16_t)((w >> 14) & 0x3fff);
		px[x + 2] = (uint16_t)((w >> 28) & 0x3fff);
		px[x + 3] = (uint16_t)((w >> 42) & 0x3fff);
	}
}

static void
cam_to_raw10(void)
{
	uint64_t began = mach_absolute_time(), ns;

	if (lc_buf_c != 0) {
		FlushPoC_DcacheRegion(lc_buf_c, lc_stride * LC_SV_H);
	}
	for (unsigned oy = 0; oy < LC_OUT_H; oy++) {
		/* output line oy = 2 cy + dy: input lines 4 cy + dy and 4 cy + dy + 2 */
		unsigned y0 = (oy / 2u) * 4u + (oy & 1u);
		uint8_t *o = lc_r10 + (size_t)oy * LC_R10_STRIDE;

		cam_line(y0, 0);
		cam_line(y0 + 2u, 1);
		for (unsigned ox = 0; ox < LC_OUT_W; ox += 4, o += 5) {
			uint8_t lo = 0;

			for (unsigned i = 0; i < 4; i++) {
				unsigned x = ox + i, x0 = (x / 2u) * 4u + (x & 1u);
				uint32_t sum = (uint32_t)lc_line_px[0][x0] + lc_line_px[0][x0 + 2u] + lc_line_px[1][x0] + lc_line_px[1][x0 + 2u];
				uint32_t v = sum >> 6;  /* the average (>> 2), 14 bits to 10 (>> 4) */

				o[i] = (uint8_t)(v >> 2);
				lo |= (uint8_t)((v & 3u) << (2 * i));
			}
			o[4] = lo;
		}
	}
	absolutetime_to_nanoseconds(mach_absolute_time() - began, &ns);
	lc_conv_ns += ns;
	if (++lc_conv_count == 1 || lc_conv_count % 100 == 0) {
		printf("LAPIS CAM: frame %llu binned to %ux%u in %llu ms (%llu ms each on average)\n", (unsigned long long)lc_conv_count,
		    LC_OUT_W, LC_OUT_H, ns / 1000000, lc_conv_ns / lc_conv_count / 1000000);
	}
}

static int
cam_dev_open(__unused dev_t dev, __unused int flags, __unused int type, __unused struct proc *p)
{
	return 0;
}

static int
cam_dev_close(__unused dev_t dev, __unused int flags, __unused int type, __unused struct proc *p)
{
	return 0;
}

static int
cam_dev_read(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	struct hakios_camera_frame h;
	uint64_t want = (uint64_t)uio_resid(uio);
	int error;

	if (want < sizeof(h)) {
		return EINVAL;
	}
	if (!__atomic_load_n(&lc_live, __ATOMIC_ACQUIRE) || lc_r10 == NULL) {
		lc_sleep_ms(1000);
		return EAGAIN;
	}
	if (want < sizeof(h) + (uint64_t)LC_R10_STRIDE * LC_OUT_H) {
		cam_header(&h);
		return uiomove((caddr_t)&h, (int)sizeof(h), uio);
	}
	if (!lc_take(1000)) {
		return EAGAIN;
	}
	if (!sv_grab(500)) {
		lc_give();
		return EAGAIN;
	}
	lc_seq++;
	cam_header(&h);
	cam_to_raw10();
	error = uiomove((caddr_t)&h, (int)sizeof(h), uio);
	if (error == 0) {
		error = uiomove((caddr_t)lc_r10, (int)(LC_R10_STRIDE * LC_OUT_H), uio);
	}
	lc_give();
	return error;
}

static int
cam_dev_write(__unused dev_t dev, struct uio *uio, __unused int ioflag)
{
	struct hakios_camera_command c;
	static unsigned said;
	int error;

	if ((uint64_t)uio_resid(uio) < sizeof(c)) {
		return EINVAL;
	}
	error = uiomove((caddr_t)&c, (int)sizeof(c), uio);
	if (error != 0) {
		return error;
	}
	uio_setresid(uio, 0);                   /* what follows (a KEEP's picture) is taken and dropped */
	if (c.command == HAKIOS_CAMERA_FOCUS && lc_focus != HAKIOS_CAMERA_NO_FOCUS) {
		static unsigned focus_said;

		if (!lc_take(1000)) {
			return EBUSY;
		}
		error = vcm_pos(c.a) ? 0 : EIO;
		lc_give();
		if (focus_said++ < 40 || (focus_said % 100) == 0) {
			printf("LAPIS CAM: focus %u%s\n", c.a, error ? " (not written)" : "");
		}
		return error;
	}
	if (c.command != HAKIOS_CAMERA_EXPOSURE) {
		if (said++ < 8) {
			printf("LAPIS CAM: command %u (%u %u %u %u) taken, not done\n", c.command, c.a, c.b, c.c, c.d);
		}
		return 0;
	}
	if (!__atomic_load_n(&lc_live, __ATOMIC_ACQUIRE)) {
		return 0;
	}
	if (c.a > LC_FRAME_LINES - LC_MARGIN) {
		c.a = LC_FRAME_LINES - LC_MARGIN;
	}
	if (!lc_take(1000)) {
		return EBUSY;
	}
	error = sensor_exposure(c.a, c.b) ? 0 : EIO;
	lc_give();
	if (said++ < 8 || (said % 200) == 0) {
		printf("LAPIS CAM: exposure %u lines, gain %#x (asked %u, %#x)\n", lc_exp, lc_gain, c.a, c.b);
	}
	return error;
}

static const struct cdevsw cam_cdevsw = {
	.d_open = cam_dev_open, .d_close = cam_dev_close, .d_read = cam_dev_read, .d_write = cam_dev_write,
	.d_ioctl = eno_ioctl, .d_stop = eno_stop, .d_reset = eno_reset, .d_select = eno_select,
	.d_mmap = eno_mmap, .d_strategy = eno_strat, .d_type = 0
};

static void
cam_dev_make(void)
{
	int major = cdevsw_add(-1, &cam_cdevsw);

	if (major < 0 || devfs_make_node(makedev(major, 0), DEVFS_CHAR, UID_ROOT, GID_WHEEL, 0666, "hakios-camera") == NULL) {
		printf("LAPIS CAM: /dev/hakios-camera cannot be made\n");
		return;
	}
	printf("LAPIS CAM: /dev/hakios-camera made (RWFRAME1); frames once the sensor streams\n");
}

static void
cam_dev_live(void)
{
	lc_r10 = kalloc_data(LC_R10_STRIDE * LC_OUT_H, Z_WAITOK);
	if (lc_r10 == NULL) {
		printf("LAPIS CAM: no memory for the RAW10 frame\n");
		return;
	}
	vcm_on();
	lc_buf_c = ml_io_map_unmappable((vm_offset_t)lc_buf_pa, lc_buf_size, VM_WIMG_DEFAULT);
	if (lc_buf_c != 0) {
		FlushPoC_DcacheRegion(lc_buf_c, lc_buf_size);
	}
	__atomic_store_n(&lc_live, 1u, __ATOMIC_RELEASE);
	printf("LAPIS CAM: /dev/hakios-camera live: %ux%u RAW10 GBRG (the whole sensor binned 2x2), stride %u, exposure %u gain %#x; read %s\n",
	    LC_OUT_W, LC_OUT_H, LC_R10_STRIDE, lc_exp, lc_gain, lc_buf_c != 0 ? "cached" : "uncached");
}

static void
stream_test(void)
{
	unsigned writes = 0, failed = 0, bytes = 0;
	uint64_t began = mach_absolute_time(), ns;

	for (unsigned off = 0; off + 4 <= sizeof(lapis_s5khpe_seq);) {
		unsigned wait = lapis_s5khpe_seq[off] | lapis_s5khpe_seq[off + 1] << 8;
		unsigned len = lapis_s5khpe_seq[off + 2] | lapis_s5khpe_seq[off + 3] << 8;

		if (off + 4 + len > sizeof(lapis_s5khpe_seq)) {
			break;
		}
		if (wait != 0) {
			lc_sleep_ms(wait);
		}
		if (!i2_write_buf(lc_i2c8, LC_SENSOR_ADDR, &lapis_s5khpe_seq[off + 4], len)) {
			if (failed++ < 5) {
				printf("LAPIS CAM: write %u (%u bytes at %#x) failed\n", writes, len,
				    lapis_s5khpe_seq[off + 4] << 8 | lapis_s5khpe_seq[off + 5]);
			}
		}
		writes++;
		bytes += len;
		off += 4 + len;
	}
	absolutetime_to_nanoseconds(mach_absolute_time() - began, &ns);
	printf("LAPIS CAM: Android's %u writes (%u bytes) replayed in %llu ms, %u failed: the last was stream on\n", writes, bytes,
	    ns / 1000000, failed);
	for (unsigned i = 0; i < 20; i++) {
		int64_t fc = i2_read(lc_i2c8, LC_SENSOR_ADDR, 0x0005, 2, 1, NULL);

		if (i < 3 || i % 5 == 4) {
			printf("LAPIS CAM: %u ms after stream on: frame counter (0x0005) %lld\n", i * 100, (long long)fc);
		}
		if (lc_mode >= 4 && lc_seninf != 0) {
			receiver_watch(i);
		}
		if (lc_sv != 0) {
			if (i == 12) {
				sv_arm();
			}
			sv_watch(i);
		}
		lc_sleep_ms(100);
	}
	if (lc_sv != 0 && lc_mode == 5) {
		sv_sweep();
	}
	if (lc_sv != 0 && lc_mode >= 6) {
		return;                                 /* the stream stays on for /dev/hakios-camera */
	}
	{
		static const uint8_t off_cmd[] = { 0x01, 0x00, 0x00 };

		(void)i2_write_buf(lc_i2c8, LC_SENSOR_ADDR, off_cmd, sizeof(off_cmd));
		lc_sleep_ms(50);
		printf("LAPIS CAM: stream off; frame counter %lld\n", (long long)i2_read(lc_i2c8, LC_SENSOR_ADDR, 0x0005, 2, 1, NULL));
	}
}

static void
lc_thread(void *arg __unused, wait_result_t wr __unused)
{
	lc_sleep_ms((unsigned)lc_delay * 1000);
	lc_gpio = ml_io_map(LC_GPIO_PA, 0x1000);
	lc_topck = ml_io_map(LC_TOPCK_PA, 0x1000);
	lc_i2c6 = ml_io_map(LC_I2C6_PA, 0x1000);
	lc_i2c8 = ml_io_map(LC_I2C8_PA, 0x1000);
	lc_iicw = ml_io_map(LC_IICW_PA, 0x1000);
	printf("LAPIS CAM: lapiscam=%d: the main camera (S5KHPE on I2C8 at %#x)\n", lc_mode, LC_SENSOR_ADDR);
	lc_wr(lc_iicw, 0xe04, 1u << 3);         /* I2C8's clock on (write 1 to clear its gate) */
	look();
	i2c_say("I2C8 as found", lc_i2c8);
	if (lc_mode < 2) {
		printf("LAPIS CAM: done (look only)\n");
		return;
	}
	i2c8_timing_from_i2c6();
	i2c_say("I2C8 timed as I2C6", lc_i2c8);
	power(true);
	pin_say(LC_PIN_DOVDD, "DOVDD switch");
	pin_say(LC_PIN_RESET, "reset");
	pin_say(LC_PIN_MCLK, "MCLK");
	printf("LAPIS CAM: topckgen CLK_CFG_2 %#x; ET5904 enable %#llx\n", lc_rd(lc_topck, 0x30),
	    (unsigned long long)i2_read(lc_i2c6, LC_LDO_ADDR, 0x0e, 1, 1, NULL));
	for (unsigned t = 0; t < 3; t++) {
		uint32_t st = 0;
		int64_t id = i2_read(lc_i2c8, LC_SENSOR_ADDR, 0x0000, 2, 2, &st);

		printf("LAPIS CAM: sensor ID (0x0000) = %s%#llx (status %#x)%s\n", id < 0 ? "ERROR " : "",
		    (unsigned long long)(id < 0 ? 0 : id), st, id == LC_SENSOR_ID ? ": the S5KHPE ANSWERS" : "");
		if (id == LC_SENSOR_ID) {
			break;
		}
		lc_sleep_ms(20);
	}
	if (lc_mode >= 4) {
		lc_spm = ml_io_map(LC_SPM_PA, 0x1000);
		lc_ifr = ml_io_map(LC_IFR_PA, 0x1000);
		lc_cam = ml_io_map(LC_CAMSYS_PA, 0x1000);
		lc_pmif = ml_io_map(LC_PMIF_PA, 0x1000);
		if (lc_spm && lc_ifr && lc_cam && lc_pmif && receiver_power()) {
			lc_seninf = ml_io_map(LC_SENINF_PA, LC_SENINF_SIZE);
			lc_csirx = ml_io_map(LC_CSIRX_PA, LC_CSIRX_SIZE);
			if (lc_seninf && lc_csirx) {
				receiver_setup();
			} else {
				lc_seninf = 0;
			}
		} else {
			printf("LAPIS CAM: the receiver is not powered: the sensor streams alone\n");
		}
	}
	if (lc_mode >= 5 && lc_seninf != 0) {
		(void)sv_setup();
	}
	if (lc_mode >= 3) {
		stream_test();
	}
	if (lc_sv != 0 && lc_mode >= 6) {
		cam_dev_live();
		return;                                 /* powered and streaming: /dev/hakios-camera's */
	}
	if (lc_sv != 0) {
		sv_finish();
	}
	power(false);
	printf("LAPIS CAM: powered down (%u I2C errors in all)\n", lc_errors);
}

void
hakios_lapis_camera_init(void)
{
	thread_t thread;

	if (!PE_parse_boot_argn("lapiscam", &lc_mode, sizeof(lc_mode)) || lc_mode <= 0) {
		return;
	}
	(void)PE_parse_boot_argn("lapiscam_delay", &lc_delay, sizeof(lc_delay));
	(void)PE_parse_boot_argn("lapiscam_dt", &lc_dt, sizeof(lc_dt));
	(void)PE_parse_boot_argn("lapiscam_buf", &lc_buf_want, sizeof(lc_buf_want));
	if (lc_mode >= 6) {
		cam_dev_make();                 /* now: cameracaptured looks for it when it starts */
	}
	if (kernel_thread_start(lc_thread, NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
		printf("LAPIS CAM: in %d s\n", lc_delay);
	}
}

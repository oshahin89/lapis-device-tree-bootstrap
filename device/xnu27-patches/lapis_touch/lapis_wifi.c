/*
 * Lapis Wi-Fi for the hakios xnu-12377 kernel (iOS 27 track; device/xnu27-patches/apply.py 20).
 *
 * The radio is the MT6878's CONNSYS Wi-Fi with an MT6631 A-die. Everything up to a radio that scans is the shim's
 * probe that first completed a scan on 2026-12-06 (artifacts/.wifi-lps-apply, SCAN_DONE with 5 beacons; recipe in
 * device/experiments/wifi-adie-sleep-top-2026-12-06/README.md): the consys PMIC rails, the A-die's pinmux, ID, eFuse,
 * PART2 and sleep-top table, the stock low-power setting with its cmdbt program, WFSYS power, the WM CPU out of
 * reset from LK's firmware image in EMI, host ownership, WFDMA rings in the WLAN DMA reservation, PHY calibration,
 * the firmware's start command, then the stock commands Android sends before its first scan (capability, Basic
 * Config, RRM, the two country commands, NVRAM, DBDC policy and power limits, two features, the P2P BSS 4 pairs, STA
 * power save) and BSS 0 (the station) active. That code is not copied by hand: tools/lapis_wifi_port.py resolves the
 * probe's flags and maps its physical addresses, into lapis_wifi_bringup.c, included below. The probe stopped at its
 * SCAN_REQ_V2; this file takes over there (lw_ready):
 *
 *   - the station side of hakios (sys/board/sta.h) is ours: a scan is one SCAN_REQ_V2 (CID 0x03) over the channels
 *     asked for, the beacons and probe responses it hears come up RX ring 2 as 802.11 frames behind a CONNAC2X RX
 *     descriptor and are kept as hakios_sta_bss, and the firmware's SCAN_DONE (event 0x0d with our sequence) ends
 *     it. Darwin's Settings shows what the last scan heard. Joining is not done yet (EOPNOTSUPP).
 *   - en0 is made on a link of ours (sys/board/net.h), a radio, so that wifid and Settings find a Wi-Fi interface
 *     (iokit/Kernel/BoardWLAN.cpp does the rest); frames do not pass yet.
 *
 * Nothing about the networks heard goes to the log (names, addresses): only counts and the descriptors' layout.
 *
 * Polled, no interrupts: one thread brings the radio up and then empties the RX rings (2 ms while a scan runs,
 * 20 ms otherwise). Commands go through TX ring 15 (8 slots), as in the probe.
 *
 * Boot-args: lapiswifi=1 (on); lapiswifi_5g=1 (scan the 5 GHz channels that need no radar watch too; default 2.4 GHz
 * only, as the probe); lapiswifi_dwell=MS (time on each channel, default 120).
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#include <kern/clock.h>
#include <kern/locks.h>
#include <kern/thread.h>
#include <kern/sched_prim.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>
#include <sys/board/sta.h>
#include <sys/board/net.h>

#include "lapis_wifi_data.h"    /* written by apply.py: LAPIS_WIFI_HAVE_DATA, and the device's own data if there is */

extern vm_offset_t ml_io_map(vm_offset_t, vm_size_t);
extern kern_return_t thread_terminate(thread_t);

void hakios_lapis_wifi_init(void);

static void
lw_sleep_ms(unsigned ms)
{
	static int chan;
	uint64_t deadline;

	clock_interval_to_deadline(ms, NSEC_PER_MSEC, &deadline);
	(void)assert_wait_deadline(&chan, THREAD_UNINT, deadline);
	thread_block(THREAD_CONTINUE_NULL);
}

#if LAPIS_WIFI_HAVE_DATA

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"

/* ---- what the shim's code expects around it ---- */

/* the windows the bring-up reaches, mapped once (physical -> kernel virtual) */
static struct {
	uint64_t pa, size;
	vm_offset_t va;
} lw_maps[] = {
	{ 0x10001000, 0x1000 },         /* INFRACFG_AO: bus protection */
	{ 0x10005000, 0x1000 },         /* GPIO: the A-die's pinmux */
	{ 0x11ec0000, 0x1000 },         /* IOCFG_RT */
	{ 0x18000000, 0x800000 },       /* CONNSYS: conninfra, the A-die's SPI, WFSYS, WFDMA */
	{ 0x1c001000, 0x1000 },         /* SPM */
	{ 0x1c00d000, 0x1000 },         /* SRCLKEN RC */
	{ 0x1cc04000, 0x1000 },         /* PMIF: the consys rails */
	{ 0x85e00000, 0x2100000 },      /* the CONNSYS EMI reservation (LK's firmware images) and the WLAN DMA pool */
};
static volatile uint64_t lw_sink[2];
static unsigned lw_unmapped;

static uintptr_t
lw_va(uintptr_t a)
{
	if (a >= 0xffff000000000000ULL) {
		return a;       /* already ours (a descriptor's address taken in the shim's code) */
	}
	for (unsigned i = 0; i < sizeof(lw_maps) / sizeof(lw_maps[0]); i++) {
		if (a - lw_maps[i].pa < lw_maps[i].size && lw_maps[i].va) {
			return lw_maps[i].va + (a - lw_maps[i].pa);
		}
	}
	if (lw_unmapped++ < 8) {
		printf("LAPIS WIFI: an access outside the mapped windows: %#lx\n", (unsigned long)a);
	}
	return (uintptr_t)lw_sink;
}

static int
lw_pool_ok(void)
{
	for (unsigned i = 0; i < sizeof(lw_maps) / sizeof(lw_maps[0]); i++) {
		if (!lw_maps[i].va) {
			return 0;
		}
	}
	return 1;
}

/* the console and pstore of the shim are the kernel's log */
#define BLUE 0
static void con_clear(uint32_t bg) { (void)bg; }
static void con_str(const char *label, const char *s) { printf("%s: %s\n", label, s); }
static void con_hex(const char *label, uint64_t v) { printf("%s: %#llx\n", label, (unsigned long long)v); }
static void
con_hex2(const char *label, const char *a, uint32_t va, const char *b, uint32_t vb)
{
	if (b) {
		printf("%s: %s%08x%s%08x\n", label, a ? a : "", va, b, vb);
	} else {
		printf("%s: %s%08x\n", label, a ? a : "", va);
	}
}
static char ps_line[200];
static unsigned ps_len;
static void
ps_puts(const char *s)
{
	for (; *s; s++) {
		if (*s == '\n' || ps_len == sizeof(ps_line) - 1) {
			ps_line[ps_len] = 0;
			printf("%s\n", ps_line);
			ps_len = 0;
			if (*s == '\n') {
				continue;
			}
		}
		ps_line[ps_len++] = *s;
	}
}
static void
ps_hex(uint64_t v, int digits)
{
	char text[20];
	snprintf(text, sizeof(text), "%0*llx", digits, (unsigned long long)v);
	ps_puts(text);
}

/* where the shim gave up and reset the phone, the bring-up stops (and says where) */
static int lw_stopped_line;
static void __attribute__((noreturn))
lw_stop(int line)
{
	lw_stopped_line = line;
	printf("LAPIS WIFI: bring-up stopped at lapis_wifi_bringup.c:%d\n", line);
	for (;;) {
		lw_sleep_ms(3600 * 1000);
	}
}
#define dual_reboot() lw_stop(__LINE__)
#define dual_power_reboot() lw_stop(__LINE__)

/* the shim's build flags that are values, and its twifi_dma_fdt.h's layout (checked there against LK's tree) */
#define LAPIS_WIFI_ROM_CRC      0x18685c43u
#define LAPIS_WIFI_ROM_SIZE     0x1741f8u
#define WLAN_DMA_POOL_BASE      0x86b00000u
#define WLAN_DMA_POOL_SIZE      0x01400000u
#define CONNSYS_EMI_BASE        0x85e00000u
#define CONNSYS_EMI_SIZE        0x00d00000u
#define WLAN_CCIF_AP_BASE       0x18000000u
#define WLAN_CCIF_AP_SIZE       0x00700000u
#define WLAN_CCIF_STATUS_OFFSET 0x0003d010u
static int wlan_ccif_aperture_valid = 1;

static void lw_ready(unsigned next_rx[4]) __attribute__((noreturn));

/* the PMIF channel's transactions, one at a time with lapis_keys.c's (the wrappers follow the include) */
extern lck_mtx_t lapis_pmif_lock;
static uint32_t pmic_rd(uint32_t sid, uint32_t addr);
static int pmic_wr(uint32_t sid, uint32_t addr, uint32_t value);

#include "lapis_wifi_bringup.c"

static uint32_t
pmic_rd(uint32_t sid, uint32_t addr)
{
	lck_mtx_lock(&lapis_pmif_lock);
	uint32_t v = pmic_rd_unlocked(sid, addr);
	lck_mtx_unlock(&lapis_pmif_lock);
	return v;
}

static int
pmic_wr(uint32_t sid, uint32_t addr, uint32_t value)
{
	lck_mtx_lock(&lapis_pmif_lock);
	int ok = pmic_wr_unlocked(sid, addr, value);
	lck_mtx_unlock(&lapis_pmif_lock);
	return ok;
}

#pragma clang diagnostic pop

/* ---- the radio, once the bring-up has handed it over ---- */

#define LW_CMD_BASE     WLAN_DMA_POOL_BASE      /* our commands: a 4 KB buffer per TX slot, the pool's first 32 KB */
#define LW_SCAN_PAYLOAD 1192u                   /* CMD_SCAN_REQ_V2 */
#define LW_BSS_MOST     64u
#define LW_FRAME_MOST   WFDMA_RX_BUFFER

static LCK_GRP_DECLARE(lw_lock_group, "lapis-wifi");
static LCK_MTX_DECLARE(lw_lock, &lw_lock_group);

static volatile int lw_up;              /* the radio is ours */
static bool lw_powered = true;          /* as Darwin last asked (the radio itself stays on) */
static bool lw_5g;
static unsigned lw_dwell_ms = 120;
static unsigned lw_rx_next[WFDMA_RX_RINGS];
static unsigned lw_tx_slot;
static uint8_t lw_seq = 0x40;
static uint8_t lw_address[6];

static volatile int lw_scanning;
static volatile int lw_scan_done;
static uint8_t lw_scan_seq = 0x10;
static uint32_t lw_scan_state, lw_scan_count;

/* what the scan under way has heard (the RX thread fills it), and what the last one heard (Darwin reads it) */
struct lw_bss {
	struct hakios_sta_bss bss;
	uint64_t heard_at;
};
static struct lw_bss lw_new[LW_BSS_MOST], lw_heard[LW_BSS_MOST];
static unsigned lw_new_count, lw_heard_count;

/* counts for the log */
static unsigned lw_rx_events, lw_rx_frames, lw_rx_beacons, lw_rx_other, lw_layout_logged;

static uint32_t
lw_le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint16_t
lw_le16(const uint8_t *p)
{
	return (uint16_t)(p[0] | p[1] << 8);
}

/*
 * One command through TX ring 15, as wfdma_submit_set() builds them: the CONNAC2X command header (length, the
 * port/queue word, the length after the TXD, sequence, "set", CID) and the payload after the 64-byte header. Returns
 * when the device has taken it (its DIDX past the slot); the firmware's answer, if any, comes up RX ring 2.
 */
static int
lw_cmd(uint8_t cid, const uint8_t *payload, uint32_t size)
{
	unsigned slot = lw_tx_slot;
	uint32_t length = 64u + size;
	uint32_t buffer = LW_CMD_BASE + slot * 0x1000u;

	if (length > 0x1000u) {
		return EINVAL;
	}
	if (!wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, slot, 200)) {
		printf("LAPIS WIFI: TX15 busy before CID %#x (DIDX %u, slot %u)\n", cid, read_status(WFDMA_TX15 + 12), slot);
		return EBUSY;
	}
	volatile uint8_t *b = (volatile uint8_t *)lw_va(buffer);
	for (unsigned i = 0; i < 64; i++) {
		b[i] = 0;
	}
	for (unsigned i = 0; i < size; i++) {
		b[64 + i] = payload[i];
	}
	volatile uint32_t *cmd = (volatile uint32_t *)lw_va(buffer);
	if (++lw_seq == 0) {
		lw_seq = 1;
	}
	cmd[0] = 0x01000000u | length;
	cmd[1] = 0x00010000u;
	cmd[8] = length - 32u;
	cmd[9] = ((uint32_t)lw_seq << 24) | 0x0001a000u | cid;
	volatile uint32_t *tx = (volatile uint32_t *)lw_va(WFDMA_TEST_TX + slot * 16u);
	tx[0] = buffer;
	tx[1] = WFDMA_DESC_LAST | (length << 16);
	__asm__ volatile ("dsb sy" ::: "memory");
	lw_tx_slot = (slot + 1u) % WFDMA_TEST_COUNT;
	write_control(WFDMA_TX15 + 8, lw_tx_slot);
	if (!wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 1000) ||
	    !wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, lw_tx_slot, 200)) {
		printf("LAPIS WIFI: CID %#x not taken (TX %08x DIDX %u)\n", cid, tx[1], read_status(WFDMA_TX15 + 12));
		return EIO;
	}
	return 0;
}

static unsigned
lw_frequency(unsigned channel)
{
	if (channel >= 1 && channel <= 13) {
		return 2407u + 5u * channel;
	}
	if (channel == 14) {
		return 2484u;
	}
	return 5000u + 5u * channel;
}

/* a beacon or a probe response: into the scan's list, by its BSSID (nothing of it to the log) */
static void
lw_rx_beacon(const uint8_t *f, unsigned length, unsigned rxd_channel, int rssi)
{
	if (length < 24u + 12u) {
		return;
	}
	const uint8_t *bssid = f + 16;
	const uint8_t *body = f + 24;
	const uint8_t *ie = body + 12;
	unsigned ie_length = length - 24u - 12u;
	unsigned channel = rxd_channel;
	const uint8_t *ssid = NULL;
	unsigned ssid_length = 0;

	for (unsigned at = 0; at + 2u <= ie_length;) {
		unsigned id = ie[at], len = ie[at + 1];
		if (at + 2u + len > ie_length) {
			ie_length = at;         /* (a broken tail: keep what was whole) */
			break;
		}
		if (id == 0 && len <= 32u) {
			ssid = ie + at + 2;
			ssid_length = len;
		} else if (id == 3 && len == 1) {
			channel = ie[at + 2];
		}
		at += 2u + len;
	}

	lck_mtx_lock(&lw_lock);
	if (lw_scanning) {
		unsigned i;
		for (i = 0; i < lw_new_count; i++) {
			if (memcmp(lw_new[i].bss.bssid, bssid, 6) == 0) {
				break;
			}
		}
		if (i == lw_new_count && lw_new_count < LW_BSS_MOST) {
			lw_new_count++;
		}
		if (i < lw_new_count) {
			struct hakios_sta_bss *b = &lw_new[i].bss;
			memset(b, 0, sizeof(*b));
			memcpy(b->bssid, bssid, 6);
			if (ssid) {
				memcpy(b->ssid, ssid, ssid_length);
			}
			b->ssid_length = (uint8_t)ssid_length;
			b->frequency = (uint16_t)lw_frequency(channel);
			b->rssi = (int16_t)rssi;
			b->beacon_interval = lw_le16(body + 8);
			b->capability = lw_le16(body + 10);
			b->elements_length = (uint16_t)MIN(ie_length, HAKIOS_STA_ELEMENTS_MOST);
			memcpy(b->elements, ie, b->elements_length);
			lw_new[i].heard_at = mach_absolute_time();
		}
	}
	lck_mtx_unlock(&lw_lock);
}

/*
 * One RX buffer. CONNAC2X RX descriptor (gen4m nic_connac2x_rx.h): DW0 byte count [15:0], packet type [31:27] (7:
 * the firmware's own, events; 2: a received frame); DW1 group valid [15:11]; DW2 header offset [15:14] (x2), header
 * translated [13]; DW3 channel [15:8]. Then the groups present, in this order: 4 (16 bytes), 1 (16), 2 (8), 3 (8),
 * 5 (64, RCPI0 in its word 6), then the frame. Management frames come as the firmware's own (type 7, SW type 0x3801).
 */
static uint8_t lw_frame[LW_FRAME_MOST];

static void
lw_rx_buffer(unsigned ring, uint32_t pa, unsigned length)
{
	const volatile uint32_t *w = (const volatile uint32_t *)lw_va(pa);

	if (length < 24u || length > LW_FRAME_MOST) {
		return;
	}
	for (unsigned i = 0; i < (length + 3u) / 4u; i++) {
		uint32_t v = w[i];
		memcpy(lw_frame + 4 * i, &v, MIN(4u, length - 4 * i));
	}
	uint32_t dw0 = lw_le32(lw_frame), dw1 = lw_le32(lw_frame + 4), dw2 = lw_le32(lw_frame + 8),
	    dw3 = lw_le32(lw_frame + 12);

	if (((dw0 >> 16) & 0x380fu) == 0x3800u) {
		/* an event: header (length, packet type), id, ..., sequence at +12 */
		lw_rx_events++;
		if (length >= WFDMA_RX_HEADER + 24u && lw_frame[WFDMA_RX_HEADER + 4] == 0x0du &&
		    lw_frame[WFDMA_RX_HEADER + 12] == lw_scan_seq && lw_scanning) {
			lw_scan_state = lw_le32(lw_frame + WFDMA_RX_HEADER + 16);
			lw_scan_count = lw_le32(lw_frame + WFDMA_RX_HEADER + 20);
			lw_scan_done = 1;
		}
		return;
	}
	/*
	 * a frame: received data (type 2), or a management frame the firmware passes up (type 7 with the SW type 0x3801,
	 * as gen4m's nicRxProcessPacketType: beacons and probe responses come this way -- k63 counted them as "other",
	 * the same number as SCAN_DONE's), with the same descriptor either way
	 */
	if ((dw0 >> 27) != 2u && ((dw0 >> 16) & 0x380fu) != 0x3801u) {
		lw_rx_other++;
		return;
	}
	lw_rx_frames++;
	unsigned groups = (dw1 >> 11) & 0x1fu;
	unsigned at = 24u;
	at += (groups & 8u) ? 16u : 0u;
	at += (groups & 1u) ? 16u : 0u;
	at += (groups & 2u) ? 8u : 0u;
	at += (groups & 4u) ? 8u : 0u;
	int rssi = -70;
	if (groups & 16u) {
		if (at + 64u <= length) {
			unsigned rcpi = lw_frame[at + 24];
			if (rcpi > 0 && rcpi <= 220u) {
				rssi = (int)rcpi / 2 - 110;
			}
		}
		at += 64u;
	}
	at += ((dw2 >> 14) & 3u) * 2u;
	unsigned bytes = MIN(length, dw0 & 0xffffu);
	unsigned fc = at + 2u <= bytes ? lw_le16(lw_frame + at) : 0xffffu;
	if (lw_layout_logged < 6) {
		/* the layout, to check this parse against the hardware: no frame bytes past the frame control */
		lw_layout_logged++;
		printf("LAPIS WIFI RX: ring %u len %u DW0 %08x DW1 %08x DW2 %08x DW3 %08x groups %#x frame at %u fc %#06x\n",
		    ring, length, dw0, dw1, dw2, dw3, groups, at, fc);
	}
	if ((dw2 & (1u << 13)) || at >= bytes) {
		return;         /* (translated to Ethernet: a data frame, not for the scan) */
	}
	if ((fc & 0xfcu) == 0x80u || (fc & 0xfcu) == 0x50u) {
		lw_rx_beacons++;
		lw_rx_beacon(lw_frame + at, bytes - at, (dw3 >> 8) & 0xffu, rssi);
	}
}

/* what one RX ring has finished: handed on, and the descriptor given back (as replenish_wfdma_rx) */
static unsigned
lw_rx_ring(unsigned ring)
{
	unsigned count;

	for (count = 0; count < WFDMA_TEST_COUNT; count++) {
		unsigned index = lw_rx_next[ring];
		uintptr_t desc = WFDMA_TEST_RX + (ring * WFDMA_TEST_COUNT + index) * 16;
		uint32_t status = read_status(desc + 4);
		if (!(status & WFDMA_DESC_DONE)) {
			break;
		}
		__asm__ volatile ("dsb sy" ::: "memory");
		uint32_t buffer = wfdma_rx_buffer(ring, index);
		lw_rx_buffer(ring, buffer, (status >> 16) & 0x3fffu);
		volatile uint32_t *words = (volatile uint32_t *)lw_va(desc);
		words[0] = buffer;
		words[2] = 0;
		words[1] = (status & ~(WFDMA_DESC_DONE | 0x3fff0000u)) | (WFDMA_RX_BUFFER << 16);
		__asm__ volatile ("dsb sy" ::: "memory");
		write_control(WFDMA_RX0 + ring * 16 + 8, index);
		lw_rx_next[ring] = (index + 1u) % WFDMA_TEST_COUNT;
	}
	return count;
}

/* ---- the station side (sys/board/sta.h) ---- */

static const uint8_t lw_channels_2g[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 };
static const uint8_t lw_channels_5g[] = { 36, 40, 44, 48, 149, 153, 157, 161, 165 };

static int
lw_power(bool on)
{
	lw_powered = on;
	if (!on) {
		lck_mtx_lock(&lw_lock);
		lw_heard_count = 0;
		lck_mtx_unlock(&lw_lock);
	}
	return 0;
}

static int
lw_scan(const struct hakios_sta_scan *what)
{
	static uint8_t p[LW_SCAN_PAYLOAD];
	unsigned n = 0, dwell = what->dwell_ms ? what->dwell_ms : lw_dwell_ms;

	if (!lw_powered) {
		return ENETDOWN;
	}
	memset(p, 0, sizeof(p));
	if (what->frequency_count) {
		for (unsigned i = 0; i < what->frequency_count && n < 32u; i++) {
			unsigned f = what->frequencies[i], ch;
			if (f >= 2412u && f <= 2472u) {
				ch = (f - 2407u) / 5u;
			} else if (f == 2484u) {
				ch = 14;
			} else if (f >= 5180u && f <= 5885u && lw_5g) {
				ch = (f - 5000u) / 5u;
			} else {
				continue;
			}
			p[160 + 2 * n] = ch <= 14u ? 1 : 2;
			p[161 + 2 * n] = (uint8_t)ch;
			n++;
		}
	}
	if (n == 0) {
		for (unsigned i = 0; i < sizeof(lw_channels_2g); i++, n++) {
			p[160 + 2 * n] = 1;     /* BAND_2G4 */
			p[161 + 2 * n] = lw_channels_2g[i];
		}
		for (unsigned i = 0; lw_5g && i < sizeof(lw_channels_5g); i++, n++) {
			p[160 + 2 * n] = 2;     /* BAND_5G */
			p[161 + 2 * n] = lw_channels_5g[i];
		}
	}
	unsigned timeout = MIN(65535u, n * dwell + 1000u);
	if (++lw_scan_seq == 0) {
		lw_scan_seq = 1;
	}
	/* CMD_SCAN_REQ_V2 (gen4m wsys_cmd_handler_fw.h), passive as the probe's: no probe requests */
	p[0] = lw_scan_seq;             /* ucSeqNum: SCAN_DONE carries it back */
	p[1] = 0;                       /* BSS 0, the station */
	p[2] = 0;                       /* passive */
	p[7] = 1;                       /* version */
	p[154] = dwell & 0xffu;         /* u2ChannelDwellTime */
	p[155] = dwell >> 8;
	p[156] = timeout & 0xffu;       /* u2TimeoutValue */
	p[157] = timeout >> 8;
	p[158] = 4;                     /* SCAN_CHANNEL_SPECIFIED */
	p[159] = (uint8_t)n;
	p[828] = dwell & 0xffu;         /* u2ChannelMinDwellTime */
	p[829] = dwell >> 8;
	p[1164] = 1;                    /* ENUM_SCN_NORMAL */

	lck_mtx_lock(&lw_lock);
	lw_new_count = 0;
	lw_scan_done = 0;
	lw_scanning = 1;
	lck_mtx_unlock(&lw_lock);
	unsigned beacons_before = lw_rx_beacons;
	uint64_t start = mach_absolute_time();
	int error = lw_cmd(0x03, p, sizeof(p));
	unsigned waited = 0;
	while (!error && !lw_scan_done && waited < timeout + 5000u) {
		lw_sleep_ms(20);
		waited += 20;
	}
	lck_mtx_lock(&lw_lock);
	lw_scanning = 0;
	if (!error && lw_scan_done) {
		memcpy(lw_heard, lw_new, lw_new_count * sizeof(lw_new[0]));
		lw_heard_count = lw_new_count;
	}
	unsigned heard = lw_new_count;
	lck_mtx_unlock(&lw_lock);
	uint64_t ns;
	absolutetime_to_nanoseconds(mach_absolute_time() - start, &ns);
	printf("LAPIS WIFI: scan %u: %u channels, %s in %llu ms, state %08x, firmware count %u, frames %u, networks %u\n",
	    lw_scan_seq, n, error ? "not sent" : lw_scan_done ? "done" : "no SCAN_DONE", ns / 1000000ULL, lw_scan_state,
	    lw_scan_count, lw_rx_beacons - beacons_before, heard);
	if (error) {
		return error;
	}
	return lw_scan_done ? 0 : ETIMEDOUT;
}

static void
lw_heard_each(void (*each)(const struct hakios_sta_bss *bss, void *context), void *context)
{
	static struct hakios_sta_bss one;
	uint64_t now = mach_absolute_time();

	for (unsigned i = 0;; i++) {
		lck_mtx_lock(&lw_lock);
		if (i >= lw_heard_count) {
			lck_mtx_unlock(&lw_lock);
			break;
		}
		one = lw_heard[i].bss;
		uint64_t ns;
		absolutetime_to_nanoseconds(now - lw_heard[i].heard_at, &ns);
		one.age_ms = (uint32_t)(ns / 1000000ULL);
		lck_mtx_unlock(&lw_lock);
		each(&one, context);
	}
}

static int
lw_join(const struct hakios_sta_join *what)
{
	(void)what;
	printf("LAPIS WIFI: join asked for; not done yet\n");
	return EOPNOTSUPP;
}

static int
lw_leave(void)
{
	return 0;
}

static void
lw_state(struct hakios_sta_state *state)
{
	memset(state, 0, sizeof(*state));
	state->phase = !lw_powered ? HAKIOS_STA_OFF : lw_scanning ? HAKIOS_STA_SCANNING : HAKIOS_STA_IDLE;
}

static unsigned
lw_channel_list(struct hakios_sta_channel *channels, unsigned most)
{
	unsigned n = 0;

	for (unsigned i = 0; i < sizeof(lw_channels_2g) && n < most; i++) {
		channels[n].frequency = (uint16_t)lw_frequency(lw_channels_2g[i]);
		channels[n++].flags = HAKIOS_STA_CHANNEL_PASSIVE;
	}
	for (unsigned i = 0; lw_5g && i < sizeof(lw_channels_5g) && n < most; i++) {
		channels[n].frequency = (uint16_t)lw_frequency(lw_channels_5g[i]);
		channels[n++].flags = HAKIOS_STA_CHANNEL_PASSIVE;
	}
	return n;
}

static struct hakios_sta_ops lw_ops = {
	.power = lw_power,
	.scan = lw_scan,
	.heard = lw_heard_each,
	.join = lw_join,
	.leave = lw_leave,
	.state = lw_state,
	.channels = lw_channel_list,
};

/* ---- en0's link (sys/board/net.h): a radio, no frames yet ---- */

static bool
lw_transmit(mbuf_t packet, size_t length)
{
	(void)packet; (void)length;
	return false;
}

static struct hakios_net_link lw_link = {
	.name = "lapis-wifi",
	.unit = 0,
	.wireless = true,
	.up = false,
	.transmit = lw_transmit,
};

/*
 * Called by the bring-up where the probe would have sent its scan: BSS 0 active, every command so far taken. The
 * thread stays here for good, emptying the RX rings.
 */
static void
lw_ready(unsigned next_rx[4])
{
	for (unsigned r = 0; r < 4; r++) {
		lw_rx_next[r] = next_rx[r];
	}
	lw_tx_slot = read_status(WFDMA_TX15 + 8) % WFDMA_TEST_COUNT;
	/* the station's address: the host AIS address of the device's NVRAM (as the probe's BSS 0); never logged */
	memcpy(lw_address, wifi_nvram_data + WFDMA_HOST_AIS_MAC_OFFSET, 6);
	memcpy(lw_link.address, lw_address, 6);
	memcpy(lw_ops.address, lw_address, 6);
	lw_up = 1;
	printf("LAPIS WIFI: radio ready (TX15 CIDX %u DIDX %u; RX next %u %u %u %u)\n", lw_tx_slot,
	    read_status(WFDMA_TX15 + 12), lw_rx_next[0], lw_rx_next[1], lw_rx_next[2], lw_rx_next[3]);

	if (!hakios_net_attach(&lw_link)) {
		printf("LAPIS WIFI: en0 not made (another link has it)\n");
	}
	hakios_sta_attach(&lw_ops);

	uint64_t last_report = mach_absolute_time();
	for (;;) {
		unsigned n = 0;
		for (unsigned r = 0; r < WFDMA_RX_RINGS; r++) {
			n += lw_rx_ring(r);
		}
		uint64_t ns;
		absolutetime_to_nanoseconds(mach_absolute_time() - last_report, &ns);
		if (ns > 60ULL * NSEC_PER_SEC) {
			last_report = mach_absolute_time();
			printf("LAPIS WIFI: RX events %u frames %u beacons %u other %u; WM PC %08x\n", lw_rx_events,
			    lw_rx_frames, lw_rx_beacons, lw_rx_other, read_status(WFSYS_PC_LOG));
		}
		if (n == 0) {
			lw_sleep_ms(lw_scanning ? 2 : 20);
		}
	}
}

static void
lw_thread(void *arg, wait_result_t wr)
{
	(void)arg; (void)wr;

	for (unsigned i = 0; i < sizeof(lw_maps) / sizeof(lw_maps[0]); i++) {
		lw_maps[i].va = ml_io_map((vm_offset_t)lw_maps[i].pa, (vm_size_t)lw_maps[i].size);
		if (!lw_maps[i].va) {
			printf("LAPIS WIFI: could not map %#llx\n", lw_maps[i].pa);
			goto out;
		}
	}
	printf("LAPIS WIFI: bring-up (the shim's scan probe of 2026-12-06)%s, dwell %u ms\n",
	    lw_5g ? ", 2.4 and 5 GHz" : ", 2.4 GHz", lw_dwell_ms);
	lw_bringup(0, 1);
	printf("LAPIS WIFI: bring-up returned without the radio (see above)\n");
out:
	(void)thread_terminate(current_thread());
	thread_block(THREAD_CONTINUE_NULL);
}

void
hakios_lapis_wifi_init(void)
{
	static bool started;
	int enabled = 0, value = 0;
	thread_t thread;

	if (started) {
		return;
	}
	started = true;
	(void)PE_parse_boot_argn("lapiswifi", &enabled, sizeof(enabled));
	if (!enabled) {
		return;
	}
	if (PE_parse_boot_argn("lapiswifi_5g", &value, sizeof(value))) {
		lw_5g = value != 0;
	}
	if (PE_parse_boot_argn("lapiswifi_dwell", &value, sizeof(value)) && value >= 20 && value <= 1000) {
		lw_dwell_ms = (unsigned)value;
	}
	if (kernel_thread_start(lw_thread, NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
	} else {
		printf("LAPIS WIFI: thread start failed\n");
	}
}

#else   /* !LAPIS_WIFI_HAVE_DATA */

void
hakios_lapis_wifi_init(void)
{
	int enabled = 0;

	(void)PE_parse_boot_argn("lapiswifi", &enabled, sizeof(enabled));
	if (enabled) {
		printf("LAPIS WIFI: built without the device's Wi-Fi data (device/xnu27-patches/lapis_wifi_private)\n");
	}
}

#endif

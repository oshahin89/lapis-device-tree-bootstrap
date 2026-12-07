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
 *     it. Darwin's Settings shows what the last scan heard.
 *   - a join is stock Android's, as traced (device/captures/lapis_wifi_stock_join_2026-12-06.txt): BSS info, a
 *     channel request, the access point's record, open authentication and the association request as management
 *     frames through TX15 behind a TXD, then the BSS connected and the record complete; with WPA2 the 4-way
 *     handshake in here (lapis_wifi_crypto.h), its EAPOL frames through the data ring, and the keys to the
 *     firmware. 802.11n at 20 MHz at most; WPA2-PSK with CCMP (and a TKIP group) or open; no PMF, no SAE.
 *   - en0 is made on a link of ours (sys/board/net.h), a radio, so that wifid and Settings find a Wi-Fi interface
 *     (iokit/Kernel/BoardWLAN.cpp does the rest); joined, frames pass as Ethernet both ways, the firmware
 *     translating (TX ring 0, cut-through, out; the RX rings in).
 *
 * Nothing about the networks heard goes to the log (names, addresses): only counts and the descriptors' layout.
 *
 * Polled, no interrupts: one thread brings the radio up and then empties the RX rings (2 ms while a scan runs,
 * 20 ms otherwise). Commands go through TX ring 15 (8 slots), as in the probe.
 *
 * Boot-args: lapiswifi=1 (on); lapiswifi_5g=1 (scan the 5 GHz channels that need no radar watch too; default 2.4 GHz
 * only, as the probe); lapiswifi_dwell=MS (time on each channel, default 120); lapiswifi_wide=0 (join at 20 MHz only;
 * default 40/80 MHz on 5 GHz where the access point runs it).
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
/*
 * A join step to the log, and the log to the flash at once (ufs.c, apply.py 20): k67 panicked within 2 s of its join,
 * before the sweetlog writer's next flush, and none of the join reached the log.
 */
extern void lapis_log_flush_now(void);
#define LW_SAY(...) do { printf(__VA_ARGS__); lapis_log_flush_now(); } while (0)
static void lw_tx0_setup(void);		/* the data ring, set up by the bring-up with the others */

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

#include <sys/random.h>
#include "lapis_wifi_crypto.h"

#define LW_CMD_BASE     WLAN_DMA_POOL_BASE      /* TX15's buffers: 4 KB per slot, the pool's first 32 KB */
#define LW_SCAN_PAYLOAD 1192u                   /* CMD_SCAN_REQ_V2 */
#define LW_BSS_MOST     64u
#define LW_FRAME_MOST   WFDMA_RX_BUFFER

/*
 * The data ring, TX ring 0 (soc7_0's "AP DATA0"): CONNAC2X cut-through, as gen4m's halWpdmaWriteMsdu. The DMA
 * descriptor covers the TXD (32 bytes) and the TXP after it (32: the MSDU token and the frame's address and length);
 * the hardware fetches the frame itself from the address in the TXP. Each slot's buffer holds the three: TXD, TXP,
 * the Ethernet frame at +64 (the firmware translates it to 802.11: the TXD says "802.3").
 */
#define LW_TX0_COUNT    32u
#define LW_TX0_DESC     (WLAN_DMA_POOL_BASE + 0x10000u)
#define LW_TX0_BUF      (WLAN_DMA_POOL_BASE + 0x20000u)
#define LW_TX0_STRIDE   0x800u
#define LW_TX0_PREFETCH 0x02000004u             /* soc7_0asicConnac2xWfdmaManualPrefetch: after RX0-7's, TX15's 0x02c00004 */
#define WFDMA_TX0_PREFETCH (WFSYS_HOST_WFDMA + 0x600)

/* the station's entries in the firmware's tables: as stock Android's join (device/captures/lapis_wifi_stock_join_2026-12-06.txt) */
#define LW_WLAN_STA     6u                      /* the access point's WTBL entry */
#define LW_WLAN_BMC     5u                      /* BSS 0's broadcast entry (the bring-up's BSS activation) */

static LCK_GRP_DECLARE(lw_lock_group, "lapis-wifi");
static LCK_MTX_DECLARE(lw_lock, &lw_lock_group);
static LCK_MTX_DECLARE(lw_tx_lock, &lw_lock_group);

static volatile int lw_up;              /* the radio is ours */
static bool lw_powered = true;          /* as Darwin last asked (the radio itself stays on) */
static bool lw_5g;
static bool lw_wide = true;          /* 40 and 80 MHz on 5 GHz (boot-arg lapiswifi_wide=0: 20 MHz only) */
static volatile int lw_rssi_live;      /* the joined access point as its data frames are heard (dBm x 16; 0: not yet) */
static unsigned lw_dwell_ms = 120;
static unsigned lw_rx_next[WFDMA_RX_RINGS];
static unsigned lw_tx_slot;
static uint8_t lw_seq = 0x40;
static uint8_t lw_address[6];
static int lw_tx0_ok;
static unsigned lw_tx0_cidx;
static uint16_t lw_token;
static uint8_t lw_pid = 0x20;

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
#define LW_HEARD_KEEP_S 90       /* how long a network another scan did not hear stays joinable */
static unsigned lw_new_count, lw_heard_count;

/* the join: what the station is doing, and what the RX thread hands the joining thread */
static volatile int lw_phase = HAKIOS_STA_IDLE;
static volatile int lw_last_error;
static volatile int lw_link_up;         /* frames pass (en0's link is up) */
static volatile int lw_secure;          /* the keys are in: data frames go out protected */
static struct hakios_sta_bss lw_bss_joined;
static uint8_t lw_bssid[6];
static volatile int lw_ch_granted, lw_ch_status;
static uint8_t lw_ch_token;
static volatile unsigned lw_mgmt_length;
static uint8_t lw_mgmt[512];
#define LW_EAPOL_SLOTS  4u
#define LW_EAPOL_MOST   600u
static uint8_t lw_eapol[LW_EAPOL_SLOTS][LW_EAPOL_MOST];
static unsigned lw_eapol_length[LW_EAPOL_SLOTS];
static volatile unsigned lw_eapol_in, lw_eapol_out;

/* counts for the log */
static unsigned lw_rx_events, lw_rx_frames, lw_rx_beacons, lw_rx_other, lw_layout_logged;
static unsigned lw_rx_data, lw_rx_data_raw, lw_rx_eapol, lw_data_logged, lw_events_logged;
static unsigned lw_tx_data, lw_tx_dropped;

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

static void
lw_put32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

static void
lw_put16(uint8_t *p, uint16_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

/* the data ring, set up by the bring-up with TX15 and the RX rings, before the DMA is switched on */
static void
lw_tx0_setup(void)
{
	volatile uint32_t *d = (volatile uint32_t *)lw_va(LW_TX0_DESC);

	for (unsigned i = 0; i < LW_TX0_COUNT; i++) {
		d[4 * i] = 0;
		d[4 * i + 1] = WFDMA_DESC_DONE;        /* (as halWpdmaInitTxRing: the CPU's) */
		d[4 * i + 2] = 0;
		d[4 * i + 3] = 0;
	}
	set_wfdma_ring(WFDMA_TX0, LW_TX0_DESC, LW_TX0_COUNT, 0);
	write_control(WFDMA_TX0_PREFETCH, LW_TX0_PREFETCH);
	lw_tx0_ok = wfdma_ring_matches(WFDMA_TX0, LW_TX0_DESC, LW_TX0_COUNT, 0) &&
	    read_status(WFDMA_TX0_PREFETCH) == LW_TX0_PREFETCH;
	printf("LAPIS WIFI: data ring (TX0): %s\n", lw_tx0_ok ? "set up" : "NOT SET UP (no frames will be sent)");
}

/*
 * `length` bytes, as they are (a command with its header, or a management frame behind its TXD), through TX ring 15.
 * Returns when the device has taken them (its DIDX past the slot). With lw_tx_lock held.
 */
static int
lw_tx15(const uint8_t *data, uint32_t length, unsigned what)
{
	unsigned slot = lw_tx_slot;
	uint32_t buffer = LW_CMD_BASE + slot * 0x1000u;

	if (length > 0x1000u) {
		return EINVAL;
	}
	if (!wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, slot, 200)) {
		printf("LAPIS WIFI: TX15 busy before %#x (DIDX %u, slot %u)\n", what, read_status(WFDMA_TX15 + 12), slot);
		return EBUSY;
	}
	volatile uint32_t *b = (volatile uint32_t *)lw_va(buffer);
	for (unsigned i = 0; i < (length + 3u) / 4u; i++) {
		uint32_t v = 0;
		memcpy(&v, data + 4 * i, MIN(4u, length - 4 * i));
		b[i] = v;
	}
	volatile uint32_t *tx = (volatile uint32_t *)lw_va(WFDMA_TEST_TX + slot * 16u);
	tx[0] = buffer;
	tx[1] = WFDMA_DESC_LAST | (length << 16);
	__asm__ volatile ("dsb sy" ::: "memory");
	lw_tx_slot = (slot + 1u) % WFDMA_TEST_COUNT;
	write_control(WFDMA_TX15 + 8, lw_tx_slot);
	if (!wait_status_ms((uintptr_t)&tx[1], WFDMA_DESC_DONE, WFDMA_DESC_DONE, 1000) ||
	    !wait_status_ms(WFDMA_TX15 + 12, UINT32_MAX, lw_tx_slot, 200)) {
		printf("LAPIS WIFI: %#x not taken (TX %08x DIDX %u)\n", what, tx[1], read_status(WFDMA_TX15 + 12));
		return EIO;
	}
	return 0;
}

/*
 * One command, as wfdma_submit_set() builds them: the CONNAC2X command header (length, the port/queue word, the
 * length after the TXD, sequence, "set", CID) and the payload after the 64-byte header. The firmware's answer, if
 * any, comes up RX ring 2.
 */
static int
lw_cmd(uint8_t cid, const uint8_t *payload, uint32_t size)
{
	static uint8_t c[0x1000];
	uint32_t length = 64u + size;
	int error;

	if (length > sizeof(c)) {
		return EINVAL;
	}
	lck_mtx_lock(&lw_tx_lock);
	memset(c, 0, 64);
	memcpy(c + 64, payload, size);
	if (++lw_seq == 0) {
		lw_seq = 1;
	}
	lw_put32(c, 0x01000000u | length);
	lw_put32(c + 4, 0x00010000u);
	lw_put32(c + 32, length - 32u);
	lw_put32(c + 36, ((uint32_t)lw_seq << 24) | 0x0001a000u | cid);
	error = lw_tx15(c, length, cid);
	lck_mtx_unlock(&lw_tx_lock);
	return error;
}

/*
 * A management frame (authentication, association request) through TX ring 15 behind its TXD: CONNAC2X keeps
 * management frames off the data rings (gen4m CFG_TX_MGMT_BY_DATA_Q 0: nicTxCmd, COMMAND_TYPE_MANAGEMENT_FRAME). The
 * TXD is stock Android's for the same frames (the capture above): queue ALTX0, 802.11 header, the access point's
 * WTBL entry, fixed rate 0x4b, a TX status asked for (PID).
 */
static int
lw_mgmt_tx(const uint8_t *frame, unsigned length, uint32_t dw3)
{
	static uint8_t m[32 + 512];
	unsigned subtype = (frame[0] >> 4) & 0xfu;
	int error;

	if (length > 512u) {
		return EINVAL;
	}
	lck_mtx_lock(&lw_tx_lock);
	if (++lw_pid >= 0x7f) {
		lw_pid = 0x20;
	}
	lw_put32(m, 0x21100000u | (32u + length));
	lw_put32(m + 4, 0x80026400u | LW_WLAN_STA);
	lw_put32(m + 8, 0x801e0200u | subtype);
	lw_put32(m + 12, dw3);
	lw_put32(m + 16, 0);
	lw_put32(m + 20, 0x200u | lw_pid);
	lw_put32(m + 24, 0x004b0000u);
	lw_put32(m + 28, subtype << 16);
	memcpy(m + 32, frame, length);
	error = lw_tx15(m, 32u + length, 0x100u | (subtype << 4));
	lck_mtx_unlock(&lw_tx_lock);
	return error;
}

/*
 * An Ethernet frame through the data ring. The TXDs are stock Android's: EAPOL at a fixed rate with a TX status
 * (queue 3, TID 6), other frames plain (queue 1), protected once the keys are in. Does not wait for the frame to go;
 * a full ring drops it. With lw_tx_lock held.
 */
static int
lw_data_tx(const uint8_t *frame, unsigned length, bool eapol)
{
	if (!lw_tx0_ok || length < 14u || length > HAKIOS_NET_FRAME_MAX) {
		return EINVAL;
	}
	unsigned slot = lw_tx0_cidx, next = (slot + 1u) % LW_TX0_COUNT;
	if (next == read_status(WFDMA_TX0 + 12) % LW_TX0_COUNT) {
		lw_tx_dropped++;
		return ENOBUFS;
	}
	uint32_t buffer = LW_TX0_BUF + slot * LW_TX0_STRIDE;
	uint32_t w[16];
	memset(w, 0, sizeof(w));
	if (eapol) {
		if (++lw_pid >= 0x7f) {
			lw_pid = 0x20;
		}
		w[0] = 0x060a0000u | (32u + length);
		w[1] = 0x80608400u | LW_WLAN_STA;
		w[2] = 0x80000000u;
		w[3] = 0x1000f000u;
		w[5] = 0x200u | lw_pid;
		w[6] = 0x004b0000u;
	} else {
		w[0] = 0x020a0000u | (32u + length);
		w[1] = 0x80008400u | LW_WLAN_STA;
		w[3] = 0x0000f000u | (lw_secure ? 2u : 0u);
	}
	w[7] = 0x30000000u;
	lw_token = (uint16_t)((lw_token + 1u) & 0xffu);
	w[8] = 0x8000u | lw_token;                     /* TXP: au2MsduId[0], valid */
	w[10] = buffer + 64u;                          /* arPtrLen[0]: u4Ptr0 */
	w[11] = (length & 0xfffu) | 0x8000u;           /* u2Len0, "MSDU last" (fillTxDescAppendByHostV2) */
	volatile uint32_t *b = (volatile uint32_t *)lw_va(buffer);
	for (unsigned i = 0; i < 16; i++) {
		b[i] = w[i];
	}
	for (unsigned i = 0; i < (length + 3u) / 4u; i++) {
		uint32_t v = 0;
		memcpy(&v, frame + 4 * i, MIN(4u, length - 4 * i));
		b[16 + i] = v;
	}
	volatile uint32_t *d = (volatile uint32_t *)lw_va(LW_TX0_DESC + slot * 16u);
	d[0] = buffer;
	d[2] = 0;
	d[3] = 0;
	d[1] = WFDMA_DESC_LAST | (64u << 16);
	__asm__ volatile ("dsb sy" ::: "memory");
	lw_tx0_cidx = next;
	write_control(WFDMA_TX0 + 8, next);
	lw_tx_data++;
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

static unsigned
lw_channel_of(unsigned frequency)
{
	if (frequency == 2484u) {
		return 14;
	}
	return frequency < 5000u ? (frequency - 2407u) / 5u : (frequency - 5000u) / 5u;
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

static void lw_lost(int error, const char *why);

/* an authentication or association answer, a deauthentication or disassociation: from our access point, to us */
static void
lw_rx_mgmt(const uint8_t *f, unsigned length)
{
	unsigned subtype = (f[0] >> 4) & 0xfu;

	if (length < 24u || memcmp(f + 4, lw_address, 6) != 0 || memcmp(f + 10, lw_bssid, 6) != 0) {
		return;
	}
	if (subtype == 0xc || subtype == 0xa) {
		unsigned reason = length >= 26u ? lw_le16(f + 24) : 0;
		printf("LAPIS WIFI: the access point %s us (reason %u)\n", subtype == 0xc ? "DEAUTHENTICATES" : "DISASSOCIATES",
		    reason);
		if (lw_phase == HAKIOS_STA_JOINED) {
			lw_lost(ECONNRESET, "deauthenticated");
		}
		lck_mtx_lock(&lw_lock);
		lw_mgmt_length = MIN(length, sizeof(lw_mgmt));
		memcpy(lw_mgmt, f, lw_mgmt_length);
		lck_mtx_unlock(&lw_lock);
		return;
	}
	if (subtype == 0xb || subtype == 0x1 || subtype == 0x3) {
		lck_mtx_lock(&lw_lock);
		lw_mgmt_length = MIN(length, sizeof(lw_mgmt));
		memcpy(lw_mgmt, f, lw_mgmt_length);
		lck_mtx_unlock(&lw_lock);
	}
}

/* an Ethernet frame the firmware has translated: EAPOL to the handshake, the rest to en0 once frames pass */
static void
lw_rx_ethernet(const uint8_t *e, unsigned length)
{
	if (length < 14u) {
		return;
	}
	unsigned type = (unsigned)e[12] << 8 | e[13];
	lw_rx_data++;
	if (type == 0x888eu) {
		lw_rx_eapol++;
		lck_mtx_lock(&lw_lock);
		if (lw_eapol_in - lw_eapol_out < LW_EAPOL_SLOTS && length <= LW_EAPOL_MOST) {
			unsigned slot = lw_eapol_in % LW_EAPOL_SLOTS;
			memcpy(lw_eapol[slot], e, length);
			lw_eapol_length[slot] = length;
			lw_eapol_in++;
		}
		lck_mtx_unlock(&lw_lock);
		return;
	}
	if (lw_link_up) {
		hakios_net_input(e, length);
	}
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
		/* an event: header (length, packet type), id at +4, sequence at +5, its payload from +12 */
		const uint8_t *event = lw_frame + WFDMA_RX_HEADER;
		lw_rx_events++;
		if (length < WFDMA_RX_HEADER + 16u) {
			return;
		}
		if (lw_phase == HAKIOS_STA_JOINING && lw_events_logged < 24) {
			lw_events_logged++;
			printf("LAPIS WIFI: event %#x (seq %u, %u bytes) while joining\n", event[4], event[5], length);
		}
		if (event[4] == 0x0du && length >= WFDMA_RX_HEADER + 24u && event[12] == lw_scan_seq && lw_scanning) {
			lw_scan_state = lw_le32(event + 16);
			lw_scan_count = lw_le32(event + 20);
			lw_scan_done = 1;
		} else if (event[4] == 0x10u) {
			/* EVENT_CH_PRIVILEGE: BSS, token, status (0: granted), channel ... (where it starts: checked by the log) */
			printf("LAPIS WIFI: channel event: %02x %02x %02x %02x %02x %02x (token asked %u)\n", event[12], event[13],
			    event[14], event[15], event[16], event[17], lw_ch_token);
			lw_ch_status = event[12 + 2];
			lw_ch_granted = 1;
		}
		return;
	}
	/*
	 * a frame: received data (type 2), or a management frame the firmware passes up (type 7 with the SW type 0x3801,
	 * as gen4m's nicRxProcessPacketType), with the same descriptor either way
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
	/*
	 * the signal: RCPI0 and RCPI1 (the two antennas) in group 3's second word, P-RXV (gen4m nic_connac2x_rx.h
	 * HAL_RX_STATUS_GET_RCPI0/1); the frames come with groups 1-3 only (k64-k68: 0x7), so group 5's RCPI, read
	 * before, never was and every network was said at -70 dBm (two bars)
	 */
	int rssi = -70;
	bool measured = false;
	if (groups & 4u) {
		unsigned g3 = at - 8u, best = 0;
		if (g3 + 8u <= length) {
			for (unsigned k = 0; k < 2; k++) {
				unsigned rcpi = lw_frame[g3 + 4u + k];
				if (rcpi > 0 && rcpi <= 220u && rcpi > best) {
					best = rcpi;
				}
			}
			if (best) {
				rssi = (int)best / 2 - 110;
				measured = true;
			}
		}
	}
	if (groups & 16u) {
		at += 64u;
	}
	at += ((dw2 >> 14) & 3u) * 2u;
	unsigned bytes = MIN(length, dw0 & 0xffffu);
	unsigned fc = at + 2u <= bytes ? lw_le16(lw_frame + at) : 0xffffu;
	if (lw_layout_logged < 6) {
		/* the layout, to check this parse against the hardware: no frame bytes past the frame control */
		lw_layout_logged++;
		printf("LAPIS WIFI RX: ring %u len %u DW0 %08x DW1 %08x DW2 %08x DW3 %08x groups %#x frame at %u fc %#06x "
		    "RSSI %d\n", ring, length, dw0, dw1, dw2, dw3, groups, at, fc, rssi);
	}
	if (at >= bytes) {
		return;
	}
	if (dw2 & (1u << 13)) {
		/* translated to Ethernet: destination, source, type (the type and length only to the log) */
		if (lw_data_logged < 8) {
			lw_data_logged++;
			printf("LAPIS WIFI RX data: ring %u DW1 %08x DW2 %08x groups %#x at %u length %u type %02x%02x\n", ring,
			    dw1, dw2, groups, at, bytes - at, bytes - at >= 14u ? lw_frame[at + 12] : 0,
			    bytes - at >= 14u ? lw_frame[at + 13] : 0);
		}
		if (measured && lw_link_up) {
			/* (an average over about 16 frames, in 1/16 dBm) */
			int live = lw_rssi_live;
			lw_rssi_live = live == 0 ? rssi * 16 : live + rssi - live / 16;
		}
		lw_rx_ethernet(lw_frame + at, bytes - at);
		return;
	}
	if ((fc & 0x0cu) == 0x08u) {
		lw_rx_data_raw++;       /* (an 802.11 data frame the firmware did not translate: not handled) */
		return;
	}
	if ((fc & 0xfcu) == 0x80u || (fc & 0xfcu) == 0x50u) {
		lw_rx_beacons++;
		lw_rx_beacon(lw_frame + at, bytes - at, (dw3 >> 8) & 0xffu, rssi);
	} else if ((fc & 0x0cu) == 0 && lw_phase != HAKIOS_STA_IDLE) {
		lw_rx_mgmt(lw_frame + at, bytes - at);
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

static int lw_leave(void);

static int
lw_power(bool on)
{
	if (!on && lw_phase != HAKIOS_STA_IDLE) {
		(void)lw_leave();
	}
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
	if (lw_phase == HAKIOS_STA_JOINED) {
		return 0;               /* (no scans while joined: the radio stays on the network's channel; the last list stands) */
	}
	if (lw_phase != HAKIOS_STA_IDLE) {
		return EBUSY;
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
		/*
		 * Merged into what earlier scans heard, by BSSID, and anything not heard for LW_HEARD_KEEP_S dropped
		 * (k97: Darwin's scans take 2.4 GHz and 5 GHz in turns, and a join asked right after a 5 GHz scan found
		 * its 2.4 GHz network gone from the list: "not heard by the last scan")
		 */
		uint64_t now = mach_absolute_time(), keep;
		unsigned kept = 0;

		nanoseconds_to_absolutetime((uint64_t)LW_HEARD_KEEP_S * NSEC_PER_SEC, &keep);
		for (unsigned i = 0; i < lw_heard_count; i++) {
			bool again = false;
			for (unsigned j = 0; j < lw_new_count && !again; j++) {
				again = memcmp(lw_new[j].bss.bssid, lw_heard[i].bss.bssid, 6) == 0;
			}
			if (!again && now - lw_heard[i].heard_at < keep && kept + lw_new_count < LW_BSS_MOST) {
				lw_heard[kept++] = lw_heard[i];
			}
		}
		memcpy(lw_heard + kept, lw_new, lw_new_count * sizeof(lw_new[0]));
		lw_heard_count = kept + lw_new_count;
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

/* ---- the join ---- */

/* what the access point's beacon says, as far as the join needs it */
struct lw_ap {
	unsigned channel, band;                 /* band: 1 2.4 GHz, 2 5 GHz (CMD_CH_PRIVILEGE's) */
	const uint8_t *rates, *ext_rates, *ht_cap, *ht_op, *rsn, *vht_cap, *vht_op;
	unsigned rates_length, ext_rates_length;
	unsigned sco;                           /* the secondary channel: 0 none, 1 above, 3 below (CMD_CH_PRIVILEGE's) */
	unsigned width;                         /* joined at: 0 20 MHz, 1 40 MHz, 2 80 MHz */
	unsigned center;                        /* the centre channel of 40 or 80 MHz */
	bool wmm, erp_protect;
	uint16_t rate_set, basic_set;           /* gen4m's RATE_SET_BIT_* */
	uint8_t group_cipher;                   /* 00-0F-AC-n: 2 TKIP, 4 CCMP */
	bool rsn_ok, mfp_required;
	unsigned dtim;
};

static void
lw_rates(struct lw_ap *ap, const uint8_t *r, unsigned n)
{
	static const struct { uint8_t rate, bit; } map[] = {
		{ 2, 0 }, { 4, 1 }, { 11, 2 }, { 22, 3 }, { 12, 6 }, { 18, 7 }, { 24, 8 }, { 36, 9 }, { 48, 10 }, { 72, 11 },
		{ 96, 12 }, { 108, 13 },
	};
	for (unsigned i = 0; i < n; i++) {
		for (unsigned j = 0; j < sizeof(map) / sizeof(map[0]); j++) {
			if ((r[i] & 0x7fu) == map[j].rate) {
				ap->rate_set |= (uint16_t)(1u << map[j].bit);
				if (r[i] & 0x80u) {
					ap->basic_set |= (uint16_t)(1u << map[j].bit);
				}
			}
		}
	}
}

static int
lw_suite_listed(const uint8_t *list, unsigned count, unsigned bytes_left, uint8_t type)
{
	for (unsigned i = 0; i < count && 4u * (i + 1u) <= bytes_left; i++) {
		if (list[4 * i] == 0x00 && list[4 * i + 1] == 0x0f && list[4 * i + 2] == 0xac && list[4 * i + 3] == type) {
			return 1;
		}
	}
	return 0;
}

static void
lw_parse_ap(const struct hakios_sta_bss *b, struct lw_ap *ap)
{
	memset(ap, 0, sizeof(*ap));
	ap->channel = lw_channel_of(b->frequency);
	ap->band = ap->channel <= 14u ? 1u : 2u;
	ap->dtim = 1;
	for (unsigned at = 0; at + 2u <= b->elements_length;) {
		const uint8_t *e = b->elements + at;
		unsigned id = e[0], len = e[1];
		if (at + 2u + len > b->elements_length) {
			break;
		}
		if (id == 1) {
			ap->rates = e;
			ap->rates_length = len;
			lw_rates(ap, e + 2, len);
		} else if (id == 50) {
			ap->ext_rates = e;
			ap->ext_rates_length = len;
			lw_rates(ap, e + 2, len);
		} else if (id == 3 && len == 1) {
			ap->channel = e[2];
		} else if (id == 5 && len >= 2) {
			ap->dtim = e[3] ? e[3] : 1;
		} else if (id == 42 && len >= 1) {
			ap->erp_protect = (e[2] & 2u) != 0;
		} else if (id == 45 && len >= 26) {
			ap->ht_cap = e;
		} else if (id == 61 && len >= 22) {
			ap->ht_op = e;
		} else if (id == 191 && len >= 12) {
			ap->vht_cap = e;
		} else if (id == 192 && len >= 5) {
			ap->vht_op = e;
		} else if (id == 48 && len >= 2) {
			ap->rsn = e;
		} else if (id == 221 && len >= 7 && e[2] == 0x00 && e[3] == 0x50 && e[4] == 0xf2 && e[5] == 2 && e[6] == 0) {
			ap->wmm = true;
		}
		at += 2u + len;
	}
	if (ap->rsn) {
		/* version, group, pairwise list, AKM list, capabilities: WPA2 with a passphrase and CCMP is what is built */
		const uint8_t *r = ap->rsn + 2;
		unsigned left = ap->rsn[1];
		if (left >= 8 && lw_le16(r) == 1 && r[2] == 0x00 && r[3] == 0x0f && r[4] == 0xac) {
			ap->group_cipher = r[5];
			unsigned pairwise = lw_le16(r + 6);
			if (left >= 8u + 4u * pairwise + 2u) {
				bool ccmp = lw_suite_listed(r + 8, pairwise, left - 8u, 4);
				const uint8_t *a = r + 8 + 4 * pairwise;
				unsigned akms = lw_le16(a), akm_left = left - 8u - 4u * pairwise - 2u;
				bool psk = lw_suite_listed(a + 2, akms, akm_left, 2);
				ap->rsn_ok = ccmp && psk && (ap->group_cipher == 4 || ap->group_cipher == 2);
				if (akm_left >= 4u * akms + 2u) {
					uint16_t caps = lw_le16(a + 2 + 4 * akms);
					ap->mfp_required = (caps & 0x40u) != 0;
				}
			}
		}
	}
	if (ap->band == 2u) {
		ap->rate_set &= 0x3fc0u;        /* (OFDM only on 5 GHz) */
		ap->basic_set &= 0x3fc0u;
	}
	if (ap->basic_set == 0) {
		ap->basic_set = ap->band == 2u ? 0x0150u : 0x000fu;
	}
	/*
	 * The width: 40 MHz where the access point runs it (HT operation: a secondary channel, any width) on 5 GHz,
	 * 80 MHz where its VHT operation says so as well; 2.4 GHz stays at 20 MHz. lapiswifi_wide=0: 20 MHz everywhere.
	 */
	if (lw_wide && ap->band == 2u && ap->ht_cap && ap->ht_op && (lw_le16(ap->ht_cap + 2) & 0x0002u)) {
		unsigned offset = ap->ht_op[3] & 3u;
		if ((offset == 1u || offset == 3u) && (ap->ht_op[3] & 0x04u)) {
			ap->sco = offset;
			ap->width = 1;
			ap->center = offset == 1u ? ap->channel + 2u : ap->channel - 2u;
			if (ap->vht_cap && ap->vht_op && ap->vht_op[2] == 1u && ap->vht_op[3] != 0) {
				ap->width = 2;
				ap->center = ap->vht_op[3];
			}
		}
	}
}

/* our RSN element: WPA2, the access point's group cipher, CCMP, PSK, no capabilities (no PMF) */
static unsigned
lw_rsn_element(const struct lw_ap *ap, uint8_t *e)
{
	static const uint8_t rsn[] = { 48, 20, 1, 0, 0x00, 0x0f, 0xac, 4, 1, 0, 0x00, 0x0f, 0xac, 4, 1, 0, 0x00, 0x0f, 0xac, 2,
		                       0, 0 };
	memcpy(e, rsn, sizeof(rsn));
	e[7] = ap->group_cipher;
	return sizeof(rsn);
}

/* the station's record of the access point (CMD_UPDATE_STA_RECORD, 204 bytes as stock's): 802.11n at 20 MHz at most */
static void
lw_sta_record(uint8_t *p, const struct lw_ap *ap, unsigned state, unsigned aid, int rssi)
{
	/*
	 * CMD_UPDATE_STA_RECORD (gen4 wsys_cmd_handler_fw.h), checked against stock's records: up to k69 everything from
	 * the RTS policy on sat 4 bytes late, which left TX A-MPDU off and the flags and BA sizes in the wrong fields
	 */
	bool vht = ap->width == 2u;
	memset(p, 0, 204);
	p[0] = 0;                       /* ucStaIndex */
	p[1] = 0x41;                    /* STA_TYPE_LEGACY_AP */
	memcpy(p + 2, lw_bssid, 6);
	lw_put16(p + 8, (uint16_t)aid);
	lw_put16(p + 10, 10);           /* listen interval */
	p[12] = 0;                      /* BSS 0 */
	p[13] = (uint8_t)((ap->band == 2u ? 0x08u : 0x03u) | (ap->ht_cap ? 0x10u : 0u) | (vht ? 0x20u : 0u));
	lw_put16(p + 14, ap->rate_set);
	lw_put16(p + 16, ap->basic_set);
	p[18] = ap->wmm ? 1 : 0;        /* ucIsQoS */
	p[20] = (uint8_t)state;
	p[23] = 1;                      /* ucVersion */
	if (ap->ht_cap) {
		const uint8_t *h = ap->ht_cap + 2;
		p[21] = 0xff;           /* ucMcsSet */
		p[24] = h[3];           /* aucRxMcsBitmask: the access point's, one or two streams */
		p[25] = h[4];
		/* u2HtCapInfo: the access point's, without 40 MHz and its short GI when joined at 20 MHz */
		lw_put16(p + 40, (uint16_t)(ap->width ? lw_le16(h) : lw_le16(h) & ~0x0042u));
		p[48] = h[2];           /* ucAmpduParam */
	}
	int rcpi = (rssi + 110) * 2;
	p[50] = (uint8_t)(rcpi < 0 ? 0 : rcpi > 220 ? 220 : rcpi);
	p[51] = 1;                      /* ucNeedResp */
	p[54] = LW_WLAN_STA;
	p[55] = 0xff;                   /* ucBMCWlanIndex */
	if (vht) {
		const uint8_t *v = ap->vht_cap + 2;
		memcpy(p + 56, v, 4);   /* u4VhtCapInfo */
		memcpy(p + 60, v + 4, 8);       /* RX MCS map, RX highest, TX MCS map, TX highest */
		unsigned nss = 0;
		for (unsigned k = 0; k < 8 && ((lw_le16(v + 4) >> (2 * k)) & 3u) != 3u; k++) {
			nss++;
		}
		p[69] = (uint8_t)(2u | ((nss ? nss - 1u : 0u) << 4));    /* ucVhtOpMode: 80 MHz, its streams */
	} else if (ap->width == 1u) {
		p[69] = 1;
	}
	p[68] = 3;                      /* ucRtsPolicy (stock's) */
	lw_put16(p + 74, 0x004b);       /* u2HwDefaultFixedRateCode */
	p[76] = ap->ht_cap ? 1 : 0;     /* ucTxAmpdu */
	p[77] = ap->ht_cap ? 1 : 0;     /* ucRxAmpdu */
	lw_put32(p + 88, 0x10);         /* u4Flags */
	p[92] = 0x40;                   /* BA sizes: 64 */
	p[93] = 0x40;
}

/* the BSS (CMD_SET_BSS_INFO, 116 bytes as stock's) */
static void
lw_bss_info(uint8_t *p, const struct lw_ap *ap, const struct hakios_sta_bss *b, bool connected, bool secured)
{
	memset(p, 0, 116);
	p[0] = 0;
	p[1] = connected ? 0 : 1;       /* MEDIA_STATE_CONNECTED / DISCONNECTED */
	p[2] = 0;                       /* infrastructure */
	p[3] = b->ssid_length;
	memcpy(p + 4, b->ssid, b->ssid_length);
	memcpy(p + 36, lw_bssid, 6);
	p[42] = ap->wmm ? 1 : 0;        /* ucIsQBSS */
	lw_put16(p + 44, ap->rate_set);
	lw_put16(p + 46, ap->basic_set);
	p[48] = connected ? 0 : 0xfe;   /* ucStaRecIdxOfAP */
	lw_put16(p + 50, 0x004b);
	p[52] = ap->band == 2u ? 3 : 1; /* ucNonHTBasicPhyType: OFDM / ERP */
	p[53] = secured ? 7 : 0;        /* AUTH_MODE_WPA2_PSK / OPEN */
	p[54] = secured ? 6 : 1;        /* ENUM_ENCRYPTION3_ENABLED / DISABLED */
	p[55] = (uint8_t)((ap->band == 2u ? 0x08u : 0x03u) | (ap->ht_cap ? 0x10u : 0u) | (ap->width == 2u ? 0x20u : 0u));
	p[58] = LW_WLAN_BMC;
	/* CMD_SET_BSS_RLM_PARAM at 68 */
	p[68] = 0;
	p[69] = (uint8_t)ap->band;
	p[70] = (uint8_t)ap->channel;
	p[71] = (uint8_t)ap->sco;       /* the secondary channel (0 at 20 MHz) */
	if (ap->width == 2u) {
		p[83] = 1;              /* ucVhtChannelWidth: 80 MHz */
		p[84] = (uint8_t)ap->center;
		memcpy(p + 86, ap->vht_op + 5, 2);  /* u2VhtBasicMcsSet: the access point's */
	}
	p[72] = ap->erp_protect ? 1 : 0;
	if (ap->ht_op) {
		const uint8_t *o = ap->ht_op + 2;
		p[73] = o[2] & 3u;      /* HT protection */
		lw_put16(p + 76, lw_le16(o + 5));   /* u2HtOpInfo3 */
		lw_put16(p + 78, lw_le16(o + 3));   /* u2HtOpInfo2 */
		p[80] = ap->width ? o[1] : (uint8_t)(o[1] & ~0x07u);    /* ucHtOpInfo1 */
	}
	p[81] = 1;                      /* short preamble */
	p[82] = ap->band == 2u || (b->capability & 0x0400u) ? 1 : 0;   /* short slot time */
	p[88] = 1;                      /* TX and RX streams */
	p[89] = 1;
	p[90] = 4;                      /* ucDBDCBand: auto */
	p[93] = 1;                      /* ucNss */
}

static int
lw_wait_flag(volatile int *flag, unsigned ms)
{
	for (unsigned waited = 0; !*flag && waited < ms; waited += 5) {
		lw_sleep_ms(5);
	}
	return *flag;
}

/* the next management answer of the given subtype (auth 0xb, association response 1 or 3), or 0 */
static unsigned
lw_wait_mgmt(unsigned subtype, unsigned ms, uint8_t *out, unsigned most)
{
	for (unsigned waited = 0; waited <= ms; waited += 5) {
		unsigned n = 0;
		lck_mtx_lock(&lw_lock);
		if (lw_mgmt_length && (((lw_mgmt[0] >> 4) & 0xfu) == subtype || ((lw_mgmt[0] >> 4) & 0xfu) == 0xcu ||
		    ((lw_mgmt[0] >> 4) & 0xfu) == 0xau)) {
			n = MIN(lw_mgmt_length, most);
			memcpy(out, lw_mgmt, n);
			lw_mgmt_length = 0;
		}
		lck_mtx_unlock(&lw_lock);
		if (n) {
			return n;
		}
		lw_sleep_ms(5);
	}
	return 0;
}

/* the next EAPOL frame from the access point (Ethernet, as received), or 0 */
static unsigned
lw_wait_eapol(unsigned ms, uint8_t *out)
{
	for (unsigned waited = 0; waited <= ms; waited += 5) {
		unsigned n = 0;
		lck_mtx_lock(&lw_lock);
		if (lw_eapol_out != lw_eapol_in) {
			unsigned slot = lw_eapol_out % LW_EAPOL_SLOTS;
			n = lw_eapol_length[slot];
			memcpy(out, lw_eapol[slot], n);
			lw_eapol_out++;
		}
		lck_mtx_unlock(&lw_lock);
		if (n) {
			return n;
		}
		lw_sleep_ms(5);
	}
	return 0;
}

static void
lw_mac_header(uint8_t *f, uint16_t fc)
{
	memset(f, 0, 24);
	lw_put16(f, fc);
	memcpy(f + 4, lw_bssid, 6);
	memcpy(f + 10, lw_address, 6);
	memcpy(f + 16, lw_bssid, 6);
}

/* EAPOL-Key (802.11 12.7.2), the descriptor at e = the frame's EAPOL header */
#define LW_KEY_INFO     5
#define LW_KEY_REPLAY   9
#define LW_KEY_NONCE    17
#define LW_KEY_RSC      65
#define LW_KEY_MIC      81
#define LW_KEY_DATA_LEN 97
#define LW_KEY_DATA     99

static int
lw_eapol_send(uint8_t *frame, unsigned eapol_length, const uint8_t kck[16])
{
	uint8_t *e = frame + 14;
	uint8_t mic[20];

	memcpy(frame, lw_bssid, 6);
	memcpy(frame + 6, lw_address, 6);
	frame[12] = 0x88;
	frame[13] = 0x8e;
	memset(e + LW_KEY_MIC, 0, 16);
	lwc_hmac_sha1(kck, 16, e, eapol_length, NULL, 0, NULL, 0, mic);
	memcpy(e + LW_KEY_MIC, mic, 16);
	lck_mtx_lock(&lw_tx_lock);
	int error = lw_data_tx(frame, 14u + eapol_length, true);
	lck_mtx_unlock(&lw_tx_lock);
	return error;
}

static int
lw_mic_ok(const uint8_t *e, unsigned eapol_length, const uint8_t kck[16])
{
	static uint8_t copy[LW_EAPOL_MOST];
	uint8_t mic[20];
	unsigned diff = 0;

	if (eapol_length > sizeof(copy)) {
		return 0;
	}
	memcpy(copy, e, eapol_length);
	memset(copy + LW_KEY_MIC, 0, 16);
	lwc_hmac_sha1(kck, 16, copy, eapol_length, NULL, 0, NULL, 0, mic);
	for (unsigned i = 0; i < 16; i++) {
		diff |= mic[i] ^ e[LW_KEY_MIC + i];
	}
	return diff == 0;
}

/* CMD_802_11_KEY (64 bytes): the pairwise key to the access point's entry, the group key to the broadcast one */
static int
lw_add_key(bool pairwise, uint8_t cipher, unsigned key_id, const uint8_t *key, unsigned key_length, const uint8_t *rsc)
{
	uint8_t p[64];

	memset(p, 0, sizeof(p));
	p[0] = 1;                       /* add */
	p[1] = pairwise ? 1 : 0;        /* TX key */
	p[2] = pairwise ? 1 : 0;        /* pairwise */
	memcpy(p + 4, lw_bssid, 6);
	p[10] = 0;                      /* BSS 0 */
	p[11] = cipher == 2 ? 2 : 4;    /* CIPHER_SUITE_TKIP / CCMP, as stock's 4 */
	p[12] = (uint8_t)key_id;
	p[13] = (uint8_t)key_length;
	p[14] = pairwise ? LW_WLAN_STA : LW_WLAN_BMC;
	memcpy(p + 16, key, key_length);
	if (rsc) {
		memcpy(p + 48, rsc, 8);
	}
	int error = lw_cmd(0x07, p, sizeof(p));
	memset(p, 0, sizeof(p));
	return error;
}

/*
 * WPA2's 4-way handshake (802.11 12.7.6) with key descriptor version 2 (HMAC-SHA1 MICs, AES key wrap): messages 1 and
 * 3 from the access point, 2 and 4 from us through the data ring, then the keys to the firmware.
 */
static int
lw_handshake(const struct lw_ap *ap, const uint8_t pmk[32], const uint8_t *rsn, unsigned rsn_length)
{
	static uint8_t in[LW_EAPOL_MOST], out[256], key_data[512];
	uint8_t snonce[32], anonce[32], ptk[48], data[76], replay[8];
	bool have_ptk = false;
	int error = ETIMEDOUT;

	read_random(snonce, sizeof(snonce));
	for (unsigned frames = 0; frames < 8; frames++) {
		unsigned n = lw_wait_eapol(frames == 0 ? 3000 : 2000, in);
		if (n == 0) {
			LW_SAY("LAPIS WIFI: handshake: no %s from the access point\n", have_ptk ? "message 3" : "message 1");
			break;
		}
		const uint8_t *e = in + 14;
		unsigned eapol_length = n - 14u;
		if (eapol_length < LW_KEY_DATA || e[1] != 3 || (e[4] != 2 && e[4] != 254)) {
			continue;
		}
		unsigned body = (unsigned)e[2] << 8 | e[3];
		eapol_length = MIN(eapol_length, 4u + body);
		unsigned info = (unsigned)e[LW_KEY_INFO] << 8 | e[LW_KEY_INFO + 1];
		unsigned data_length = (unsigned)e[LW_KEY_DATA_LEN] << 8 | e[LW_KEY_DATA_LEN + 1];
		if ((info & 7u) != 2u) {
			LW_SAY("LAPIS WIFI: handshake: key descriptor version %u (only 2, HMAC-SHA1 and AES, is done)\n", info & 7u);
			error = EOPNOTSUPP;
			break;
		}
		if (LW_KEY_DATA + data_length > eapol_length || !(info & 0x0008u) || !(info & 0x0080u)) {
			continue;       /* (not a pairwise message from the authenticator) */
		}
		if (!(info & 0x0100u)) {
			/* message 1: the access point's nonce; the keys of both nonces; message 2 with our RSN element */
			memcpy(anonce, e + LW_KEY_NONCE, 32);
			memcpy(replay, e + LW_KEY_REPLAY, 8);
			bool we_first = memcmp(lw_address, lw_bssid, 6) < 0;
			memcpy(data, we_first ? lw_address : lw_bssid, 6);
			memcpy(data + 6, we_first ? lw_bssid : lw_address, 6);
			bool snonce_first = memcmp(snonce, anonce, 32) < 0;
			memcpy(data + 12, snonce_first ? snonce : anonce, 32);
			memcpy(data + 44, snonce_first ? anonce : snonce, 32);
			lwc_prf(pmk, 32, "Pairwise key expansion", data, sizeof(data), ptk, sizeof(ptk));
			have_ptk = true;
			uint8_t *m = out + 14;
			memset(out, 0, sizeof(out));
			m[0] = e[0] == 2 ? 1 : e[0];   /* (802.1X-2001's version, as most supplicants) */
			m[1] = 3;
			m[4] = 2;
			m[LW_KEY_INFO] = 0x01;          /* MIC, pairwise, version 2 */
			m[LW_KEY_INFO + 1] = 0x0a;
			memcpy(m + LW_KEY_REPLAY, replay, 8);
			memcpy(m + LW_KEY_NONCE, snonce, 32);
			m[LW_KEY_DATA_LEN] = 0;
			m[LW_KEY_DATA_LEN + 1] = (uint8_t)rsn_length;
			memcpy(m + LW_KEY_DATA, rsn, rsn_length);
			unsigned length = LW_KEY_DATA + rsn_length;
			m[2] = (uint8_t)((length - 4u) >> 8);
			m[3] = (uint8_t)(length - 4u);
			error = lw_eapol_send(out, length, ptk);
			LW_SAY("LAPIS WIFI: handshake: message 1 in, message 2 %s\n", error ? "NOT SENT" : "out");
			if (error) {
				break;
			}
			continue;
		}
		if (!have_ptk) {
			continue;
		}
		/* message 3: checked, the group key out of its key data, message 4, the keys in */
		if (!lw_mic_ok(e, eapol_length, ptk)) {
			LW_SAY("LAPIS WIFI: handshake: message 3's MIC is wrong: the passphrase is not the network's\n");
			error = EAUTH;
			break;
		}
		if (memcmp(e + LW_KEY_NONCE, anonce, 32) != 0 || !(info & 0x1000u) || data_length < 24u ||
		    data_length > sizeof(key_data) + 8u) {
			LW_SAY("LAPIS WIFI: handshake: message 3 is not one we can use (info %#x, key data %u)\n", info,
			    data_length);
			error = EPROTO;
			break;
		}
		if (!lwc_aes_unwrap(ptk + 16, e + LW_KEY_DATA, data_length, key_data)) {
			LW_SAY("LAPIS WIFI: handshake: message 3's key data does not unwrap\n");
			error = EPROTO;
			break;
		}
		const uint8_t *gtk = NULL;
		unsigned gtk_length = 0, gtk_id = 0;
		for (unsigned at = 0; at + 2u <= data_length - 8u;) {
			const uint8_t *k = key_data + at;
			if (k[0] == 0xdd && k[1] == 0) {
				break;  /* (padding) */
			}
			if (at + 2u + k[1] > data_length - 8u) {
				break;
			}
			if (k[0] == 0xdd && k[1] >= 6u + 16u && k[2] == 0x00 && k[3] == 0x0f && k[4] == 0xac && k[5] == 1) {
				gtk_id = k[6] & 3u;
				gtk = k + 8;
				gtk_length = k[1] - 6u;
			}
			at += 2u + k[1];
		}
		uint8_t *m = out + 14;
		memset(out, 0, sizeof(out));
		m[0] = e[0] == 2 ? 1 : e[0];
		m[1] = 3;
		m[4] = 2;
		m[LW_KEY_INFO] = 0x03;          /* secure, MIC, pairwise, version 2 */
		m[LW_KEY_INFO + 1] = 0x0a;
		memcpy(m + LW_KEY_REPLAY, e + LW_KEY_REPLAY, 8);
		unsigned length = LW_KEY_DATA;
		m[2] = (uint8_t)((length - 4u) >> 8);
		m[3] = (uint8_t)(length - 4u);
		error = lw_eapol_send(out, length, ptk);
		LW_SAY("LAPIS WIFI: handshake: message 3 in (group key %s, id %u), message 4 %s\n", gtk ? "found" : "MISSING",
		    gtk_id, error ? "NOT SENT" : "out");
		if (error) {
			break;
		}
		lw_sleep_ms(20);        /* (message 4 goes out before the pairwise key is in, unprotected) */
		error = lw_add_key(true, 4, 0, ptk + 32, 16, NULL);
		if (!error && gtk) {
			error = lw_add_key(false, ap->group_cipher, gtk_id, gtk, MIN(gtk_length, 32u), e + LW_KEY_RSC);
		}
		LW_SAY("LAPIS WIFI: handshake: keys %s\n", error ? "NOT TAKEN" : "in");
		break;
	}
	memset(ptk, 0, sizeof(ptk));
	memset(key_data, 0, sizeof(key_data));
	return error;
}

static int lw_join_steps(const struct hakios_sta_join *what, const struct hakios_sta_bss *b);

static int
lw_join(const struct hakios_sta_join *what)
{
	static struct hakios_sta_bss chosen;
	bool found = false;
	bool any_bssid = !(what->bssid[0] | what->bssid[1] | what->bssid[2] | what->bssid[3] | what->bssid[4] |
	    what->bssid[5]);

	LW_SAY("LAPIS WIFI: join: asked (a name of %u bytes, %s access point, security %d, %s)\n", what->ssid_length,
	    any_bssid ? "any" : "a given", what->security, what->passphrase_length ? "a passphrase" : "a key");
	if (!lw_powered) {
		return ENETDOWN;
	}
	if (lw_phase != HAKIOS_STA_IDLE) {
		(void)lw_leave();
	}
	/* the access point: the one asked for, or the network's heard best by the last scan */
	lck_mtx_lock(&lw_lock);
	for (unsigned i = 0; i < lw_heard_count; i++) {
		const struct hakios_sta_bss *b = &lw_heard[i].bss;
		if (b->ssid_length != what->ssid_length || memcmp(b->ssid, what->ssid, what->ssid_length) != 0) {
			continue;
		}
		if (!any_bssid && memcmp(b->bssid, what->bssid, 6) != 0) {
			continue;
		}
		if (!found || b->rssi > chosen.rssi) {
			chosen = *b;
			found = true;
		}
	}
	lck_mtx_unlock(&lw_lock);
	if (!found) {
		LW_SAY("LAPIS WIFI: join: the network was not heard by the last scans (%u networks known)\n", lw_heard_count);
		lw_last_error = ENOENT;
		return ENOENT;
	}
	lw_phase = HAKIOS_STA_JOINING;
	lw_bss_joined = chosen;
	memcpy(lw_bssid, chosen.bssid, 6);
	lw_events_logged = 0;
	LW_SAY("LAPIS WIFI: join: the access point chosen (RSSI %d, capability %#x)\n", chosen.rssi, chosen.capability);
	int error = lw_join_steps(what, &chosen);
	lw_last_error = error;
	if (error) {
		uint8_t p[116];
		struct lw_ap ap;
		lw_parse_ap(&chosen, &ap);
		uint8_t abort[24];
		memset(abort, 0, sizeof(abort));
		abort[1] = lw_ch_token;
		abort[2] = 1;           /* abort the channel request */
		abort[10] = 4;
		(void)lw_cmd(0x1c, abort, sizeof(abort));
		lw_bss_info(p, &ap, &chosen, false, false);
		(void)lw_cmd(0x12, p, sizeof(p));
		memset(lw_bssid, 0, 6);
		lw_phase = HAKIOS_STA_IDLE;
		LW_SAY("LAPIS WIFI: join: FAILED (%d)\n", error);
	}
	return error;
}

static int
lw_join_steps(const struct hakios_sta_join *what, const struct hakios_sta_bss *b)
{
	static uint8_t p[256], frame[512];
	static uint8_t pmk[32];
	struct lw_ap ap;
	uint8_t rsn[24];
	unsigned rsn_length = 0, aid = 0;
	bool secured = what->security == HAKIOS_STA_WPA2_PSK;
	int error;

	lw_parse_ap(b, &ap);
	LW_SAY("LAPIS WIFI: join: channel %u (%s GHz) at %u MHz (centre %u), RSSI %d, %s%s%s, %s\n", ap.channel,
	    ap.band == 2u ? "5" : "2.4", 20u << ap.width, ap.width ? ap.center : ap.channel, b->rssi, ap.width == 2u ?
	    "802.11ac" : ap.ht_cap ? "802.11n" : "legacy", ap.wmm ? ", WMM" : "", ap.rsn ? ", RSN" : "",
	    secured ? "WPA2 with a passphrase" : "open");
	if (ap.band == 2u && !lw_5g) {
		return EOPNOTSUPP;
	}
	if (secured) {
		if (!ap.rsn || !ap.rsn_ok) {
			LW_SAY("LAPIS WIFI: join: the network does not offer WPA2-PSK with CCMP (RSN %s)\n", ap.rsn ? "other" :
			    "absent");
			return EOPNOTSUPP;
		}
		if (ap.mfp_required) {
			LW_SAY("LAPIS WIFI: join: the network requires protected management frames, which are not done\n");
			return EOPNOTSUPP;
		}
		rsn_length = lw_rsn_element(&ap, rsn);
		if (what->passphrase_length) {
			uint64_t start = mach_absolute_time(), ns;
			lwc_pbkdf2_psk(what->passphrase, what->passphrase_length, what->ssid, what->ssid_length, pmk);
			absolutetime_to_nanoseconds(mach_absolute_time() - start, &ns);
			LW_SAY("LAPIS WIFI: join: the passphrase's key made in %llu ms\n", ns / 1000000ULL);
		} else {
			memcpy(pmk, what->pmk, 32);
		}
	} else if (b->capability & 0x0010u) {
		LW_SAY("LAPIS WIFI: join: the network is protected and no passphrase was given\n");
		return EINVAL;
	}

	/* what stock Android sends, in its order: RX filter, BSS (disconnected), a channel, the record, auth, assoc */
	memset(p, 0, 68);
	p[0] = 0x0c;
	(void)lw_cmd(0x0a, p, 68);
	lw_bss_info(p, &ap, b, false, secured);
	if ((error = lw_cmd(0x12, p, 116)) != 0) {
		return error;
	}
	LW_SAY("LAPIS WIFI: join: RX filter and BSS (disconnected) sent\n");
	if (++lw_ch_token == 0) {
		lw_ch_token = 1;
	}
	memset(p, 0, 24);
	p[0] = 0;
	p[1] = lw_ch_token;
	p[2] = 0;                       /* request */
	p[3] = (uint8_t)ap.channel;
	p[4] = (uint8_t)ap.sco;         /* the secondary channel (0 at 20 MHz) */
	p[5] = (uint8_t)ap.band;
	p[6] = ap.width == 2u ? 1 : 0;  /* CW_20_40MHZ 0, CW_80MHZ 1 */
	p[7] = (uint8_t)(ap.width ? ap.center : ap.channel);
	p[10] = 4;                      /* DBDC: auto */
	lw_put32(p + 12, 4000);         /* ms */
	lw_ch_granted = 0;
	if ((error = lw_cmd(0x1c, p, 24)) != 0) {
		return error;
	}
	LW_SAY("LAPIS WIFI: join: channel %u asked (token %u)\n", ap.channel, lw_ch_token);
	if (!lw_wait_flag(&lw_ch_granted, 1500) || lw_ch_status != 0) {
		LW_SAY("LAPIS WIFI: join: the channel %s\n", lw_ch_granted ? "was refused" : "was not granted (no event)");
		return ETIMEDOUT;
	}
	LW_SAY("LAPIS WIFI: join: channel granted\n");
	lw_sta_record(p, &ap, 0, 0, b->rssi);
	if ((error = lw_cmd(0x13, p, 204)) != 0) {
		return error;
	}
	LW_SAY("LAPIS WIFI: join: station record sent; authenticating\n");

	/* open system authentication: sequence 1, and the answer's status */
	unsigned n = 0;
	for (unsigned attempt = 0; attempt < 3 && n == 0; attempt++) {
		lw_mac_header(frame, 0x00b0);
		memset(frame + 24, 0, 6);
		frame[26] = 1;          /* sequence 1 */
		lck_mtx_lock(&lw_lock);
		lw_mgmt_length = 0;
		lck_mtx_unlock(&lw_lock);
		if ((error = lw_mgmt_tx(frame, 30, 0x800ef000u)) != 0) {
			return error;
		}
		n = lw_wait_mgmt(0xb, 300, frame, sizeof(frame));
	}
	if (n < 30u || ((frame[0] >> 4) & 0xfu) != 0xb || lw_le16(frame + 28) != 0) {
		LW_SAY("LAPIS WIFI: join: authentication %s (status %u)\n", n ? "REFUSED" : "NOT ANSWERED",
		    n >= 30u ? lw_le16(frame + 28) : 0);
		return n ? ECONNREFUSED : ETIMEDOUT;
	}
	LW_SAY("LAPIS WIFI: join: authenticated\n");

	/* association: capabilities, listen interval, the name, rates, RSN, HT, WMM */
	unsigned at = 24;
	lw_mac_header(frame, 0x0000);
	lw_put16(frame + at, (uint16_t)(0x0001u | (secured ? 0x0010u : 0u) | (ap.band == 1u ? 0x0020u : 0u) |
	    (b->capability & 0x0400u)));
	lw_put16(frame + at + 2, 10);
	at += 4;
	frame[at++] = 0;
	frame[at++] = b->ssid_length;
	memcpy(frame + at, b->ssid, b->ssid_length);
	at += b->ssid_length;
	if (ap.rates) {
		memcpy(frame + at, ap.rates, 2u + ap.rates_length);
		at += 2u + ap.rates_length;
	}
	if (ap.ext_rates) {
		memcpy(frame + at, ap.ext_rates, 2u + ap.ext_rates_length);
		at += 2u + ap.ext_rates_length;
	}
	if (secured) {
		memcpy(frame + at, rsn, rsn_length);
		at += rsn_length;
	}
	if (ap.ht_cap) {
		uint8_t *h = frame + at;
		memset(h, 0, 28);
		h[0] = 45;
		h[1] = 26;
		/* SM power save off, short GI at 20 MHz; with a wider channel 40 MHz and its short GI too */
		lw_put16(h + 2, ap.width ? 0x006e : 0x002c);
		h[4] = 0x17;                    /* A-MPDU: 64 KB, 4 us spacing */
		h[5] = 0xff;                    /* MCS 0-7 */
		at += 28;
	}
	if (ap.width == 2u) {
		/* VHT capabilities: one stream, MCS 0-9, short GI at 80 MHz, A-MPDU up to 1 MB */
		uint8_t *v = frame + at;
		memset(v, 0, 14);
		v[0] = 191;
		v[1] = 12;
		lw_put32(v + 2, 0x03800020u);
		lw_put16(v + 6, 0xfffe);
		lw_put16(v + 10, 0xfffe);
		at += 14;
	}
	if (ap.wmm) {
		static const uint8_t wmm[] = { 221, 7, 0x00, 0x50, 0xf2, 2, 0, 1, 0 };
		memcpy(frame + at, wmm, sizeof(wmm));
		at += sizeof(wmm);
	}
	LW_SAY("LAPIS WIFI: join: association request of %u bytes\n", at);
	n = 0;
	for (unsigned attempt = 0; attempt < 3 && n == 0; attempt++) {
		lck_mtx_lock(&lw_lock);
		lw_mgmt_length = 0;
		lck_mtx_unlock(&lw_lock);
		if ((error = lw_mgmt_tx(frame, at, 0x800ff000u)) != 0) {
			return error;
		}
		n = lw_wait_mgmt(1, 500, p, sizeof(p));
		if (n == 0) {
			n = lw_wait_mgmt(3, 0, p, sizeof(p));
		}
	}
	unsigned subtype = n ? (p[0] >> 4) & 0xfu : 0;
	if (n < 30u || (subtype != 1 && subtype != 3) || lw_le16(p + 26) != 0) {
		LW_SAY("LAPIS WIFI: join: association %s (status %u)\n", n ? "REFUSED" : "NOT ANSWERED",
		    n >= 30u && (subtype == 1 || subtype == 3) ? lw_le16(p + 26) : 0);
		return n ? ECONNREFUSED : ETIMEDOUT;
	}
	aid = lw_le16(p + 28) & 0x3fffu;
	LW_SAY("LAPIS WIFI: join: associated (AID %u)\n", aid);

	/* the BSS connected, the record complete: as stock's after the association answer */
	if (ap.wmm) {
		static const uint8_t wmm_params[44] = {
			0x0f, 0x00, 0xff, 0x03, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x0f, 0x00, 0xff, 0x03, 0x00, 0x00,
			0x07, 0x00, 0x00, 0x00, 0x07, 0x00, 0x0f, 0x00, 0x5e, 0x00, 0x02, 0x00, 0x00, 0x00, 0x03, 0x00,
			0x07, 0x00, 0x2f, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
		};
		(void)lw_cmd(0x1d, wmm_params, sizeof(wmm_params));
	}
	lw_bss_info(p, &ap, b, true, secured);
	if ((error = lw_cmd(0x12, p, 116)) != 0) {
		return error;
	}
	lw_sta_record(p, &ap, 2, aid, b->rssi);
	if ((error = lw_cmd(0x13, p, 204)) != 0) {
		return error;
	}
	LW_SAY("LAPIS WIFI: join: BSS connected and record (state 2) sent\n");
	if (secured) {
		error = lw_handshake(&ap, pmk, rsn, rsn_length);
		memset(pmk, 0, sizeof(pmk));
		if (error) {
			return error;
		}
		lw_secure = 1;
	}
	/* the channel is the BSS's now; the power manager told; no power saving (CAM) */
	memset(p, 0, 24);
	p[1] = lw_ch_token;
	p[2] = 1;
	p[10] = 4;
	(void)lw_cmd(0x1c, p, 24);
	memset(p, 0, 12);
	p[1] = (uint8_t)ap.dtim;
	lw_put16(p + 2, (uint16_t)aid);
	lw_put16(p + 4, b->beacon_interval);
	(void)lw_cmd(0x16, p, 12);
	memset(p, 0, 4);
	(void)lw_cmd(0x05, p, 4);
	lw_phase = HAKIOS_STA_JOINED;
	lw_rssi_live = 0;
	lw_link_up = 1;
	hakios_net_link_state(true);
	LW_SAY("LAPIS WIFI: join: JOINED; frames pass (TX0 DIDX %u)\n", read_status(WFDMA_TX0 + 12));
	return 0;
}

/* the network is gone (deauthenticated, disassociated) or left */
static void
lw_lost(int error, const char *why)
{
	if (lw_link_up) {
		lw_link_up = 0;
		hakios_net_link_state(false);
	}
	lw_secure = 0;
	lw_phase = HAKIOS_STA_IDLE;
	lw_last_error = error;
	if (error) {
		printf("LAPIS WIFI: the network is lost: %s\n", why);
		hakios_sta_lost(error);
	}
}

static int
lw_leave(void)
{
	static uint8_t p[116];

	if (lw_phase == HAKIOS_STA_IDLE) {
		return 0;
	}
	struct lw_ap ap;
	lw_parse_ap(&lw_bss_joined, &ap);
	if (lw_phase == HAKIOS_STA_JOINED) {
		uint8_t f[26];
		lw_mac_header(f, 0x00c0);
		lw_put16(f + 24, 3);    /* deauthenticated: leaving */
		(void)lw_mgmt_tx(f, sizeof(f), 0x800ef000u);
	}
	lw_lost(0, "left");
	lw_bss_info(p, &ap, &lw_bss_joined, false, false);
	(void)lw_cmd(0x12, p, sizeof(p));
	memset(p, 0, 4);
	(void)lw_cmd(0x14, p, 4);       /* CMD_REMOVE_STA_RECORD */
	memset(lw_bssid, 0, 6);
	printf("LAPIS WIFI: left the network\n");
	return 0;
}

static void
lw_state(struct hakios_sta_state *state)
{
	memset(state, 0, sizeof(*state));
	state->phase = !lw_powered ? HAKIOS_STA_OFF : lw_scanning ? HAKIOS_STA_SCANNING : lw_phase;
	if (lw_phase != HAKIOS_STA_IDLE) {
		state->bss = lw_bss_joined;
		if (lw_phase == HAKIOS_STA_JOINED && lw_rssi_live != 0) {
			state->bss.rssi = lw_rssi_live / 16;
		}
	}
	state->last_error = lw_last_error;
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

/* ---- en0's link (sys/board/net.h): a radio ---- */

static bool
lw_transmit(mbuf_t packet, size_t length)
{
	static uint8_t frame[HAKIOS_NET_FRAME_MAX];

	if (!lw_link_up || length < 14u || length > sizeof(frame)) {
		return false;
	}
	lck_mtx_lock(&lw_tx_lock);
	bool sent = mbuf_copydata(packet, 0, length, frame) == 0 &&
	    lw_data_tx(frame, (unsigned)length, frame[12] == 0x88 && frame[13] == 0x8e) == 0;
	lck_mtx_unlock(&lw_tx_lock);
	return sent;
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
	printf("LAPIS WIFI: radio ready (TX15 CIDX %u DIDX %u; RX next %u %u %u %u; TX0 %s)\n", lw_tx_slot,
	    read_status(WFDMA_TX15 + 12), lw_rx_next[0], lw_rx_next[1], lw_rx_next[2], lw_rx_next[3],
	    lw_tx0_ok ? "ready" : "NOT SET UP");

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
			printf("LAPIS WIFI: RX events %u frames %u beacons %u other %u data %u (EAPOL %u, untranslated %u); TX data "
			    "%u dropped %u, TX0 CIDX %u DIDX %u; WM PC %08x\n", lw_rx_events, lw_rx_frames, lw_rx_beacons,
			    lw_rx_other, lw_rx_data, lw_rx_eapol, lw_rx_data_raw, lw_tx_data, lw_tx_dropped,
			    read_status(WFDMA_TX0 + 8), read_status(WFDMA_TX0 + 12), read_status(WFSYS_PC_LOG));
		}
		if (n == 0) {
			/* (8 slots a ring: while frames pass, 1 ms, or the rings fill between two looks) */
			lw_sleep_ms(lw_link_up ? 1 : lw_scanning || lw_phase == HAKIOS_STA_JOINING ? 2 : 20);
		}
	}
}

/*
 * conn_infra from cold (k100). The bring-up above was written against the state Android leaves: booted right after
 * Android, conn_infra is still on (CONN_PWR_CON 0xc200000d). After an iOS -> iOS restart (k98) it is off and isolated
 * (0x02000012) and everything Android's conninfra.ko set in it is gone. This is consys_hw_pwr_on()'s first-power-on
 * part from MiCode's lapis-v-oss connv2 (platform/consys_hw.c, mt6878/mt6878_pos.c, mt6878_pos_gen.c), the "_gen" path
 * (no clock-buffer API): SPM power and bus protection, the D-die's chip ID, SYSRAM reset and the EMI path, the D-die
 * efuse and SYSRAM/memory controls, the AFE patch, the WBG calibration and the PLL timings. The A-die, its sleep-top
 * table, the EMI remap and the low-power setting are the bring-up's own, after this. Only when the domain is off.
 */
#define LW_SPM          0x1c001000UL
#define LW_INFRA_AO     0x10001000UL
#define LW_AFE          0x18041000UL

static void
lw_set_mask(uintptr_t a, uint32_t value, uint32_t mask)
{
	write_control(a, (read_status(a) & ~mask) | (value & mask));
}

static int
lw_conninfra_cold_on(void)
{
	uint32_t pwr = read_status(SPM_CONN_PWR_CON);
	int ok = 1;

	if ((pwr & 0xc000000du) == 0xc000000du && !(pwr & 0x12u)) {
		printf("LAPIS WIFI COLD: conn_infra is on (CONN_PWR_CON %08x): Android's state, nothing to do\n", pwr);
		return 1;
	}
	printf("LAPIS WIFI COLD: conn_infra is off (CONN_PWR_CON %08x): powering it on as conninfra.ko does\n", pwr);
	enable_consys_rails();

	lw_set_mask(LW_SPM + 0x0, 0x0b160001u, 0xffff0001u);            /* SPM's register access key */
	write_control(SPM_CONN_PWR_CON, read_status(SPM_CONN_PWR_CON) | (1u << 2));     /* pwr_on */
	if (!wait_status_ms(SPM_CONN_PWR_CON, 1u << 30, 1u << 30, 10)) {
		printf("LAPIS WIFI COLD: no pwr_ack (CONN_PWR_CON %08x)\n", read_status(SPM_CONN_PWR_CON));
		ok = 0;
	}
	write_control(SPM_CONN_PWR_CON, read_status(SPM_CONN_PWR_CON) | (1u << 3));     /* pwr_on_s */
	if (!wait_status_ms(SPM_CONN_PWR_CON, 1u << 31, 1u << 31, 10)) {
		printf("LAPIS WIFI COLD: no pwr_ack_s (CONN_PWR_CON %08x)\n", read_status(SPM_CONN_PWR_CON));
		ok = 0;
	}
	write_control(SPM_CONN_PWR_CON, read_status(SPM_CONN_PWR_CON) & ~(1u << 4));    /* bus clock on */
	adie_delay_us(1);
	write_control(SPM_CONN_PWR_CON, read_status(SPM_CONN_PWR_CON) & ~(1u << 1));    /* isolation off */
	write_control(SPM_CONN_PWR_CON, read_status(SPM_CONN_PWR_CON) | (1u << 0));     /* out of reset */
	adie_delay_us(500);

	write_control(LW_INFRA_AO + 0xc98, 1u << 0);                    /* AP2CONN AHB RX sleep protect off */
	if (!wait_status_ms(LW_INFRA_AO + 0xc9c, 1u << 0, 0, 50)) {
		printf("LAPIS WIFI COLD: AP2CONN RX protect stays (%08x)\n", read_status(LW_INFRA_AO + 0xc9c));
		ok = 0;
	}
	write_control(LW_INFRA_AO + 0xc58, 1u << 12);                   /* AP2CONN AHB TX sleep protect off */
	if (!wait_status_ms(LW_INFRA_AO + 0xc5c, 1u << 12, 0, 50)) {
		printf("LAPIS WIFI COLD: AP2CONN TX protect stays (%08x)\n", read_status(LW_INFRA_AO + 0xc5c));
		ok = 0;
	}
	write_control(LW_INFRA_AO + 0xc48, 1u << 8);                    /* CONN2AP AXI RX sleep protect off */
	write_control(LW_INFRA_AO + 0xc98, 1u << 1);                    /* CONN2AP AXI TX sleep protect off */
	lw_sleep_ms(5);
	printf("LAPIS WIFI COLD: CONN_PWR_CON %08x, INFRA_RDY0 %08x RDY1 %08x MCU_RDY %08x\n", read_status(SPM_CONN_PWR_CON),
	    read_status(LW_INFRA_AO + 0xc4c), read_status(LW_INFRA_AO + 0xc5c), read_status(LW_INFRA_AO + 0xc9c));
	if (!ok) {
		return 0;
	}

	uint32_t id = 0;
	for (int i = 0; i < 11; i++) {
		id = read_status(0x18011000UL);
		if (id == 0x02050401u) {
			break;
		}
		lw_sleep_ms(2);
	}
	printf("LAPIS WIFI COLD: conn_infra IP version %08x (wants 02050401)\n", id);
	if (id != 0x02050401u) {
		return 0;
	}

	lw_set_mask(0x1800e120UL, 0x3u, 0x3u);                          /* SYSRAM clocks */
	for (uintptr_t a = 0x18050000UL; a < 0x18050000UL + 20 * 1024; a += 4) {
		*(volatile uint32_t *)lw_va(a) = 0;                      /* conn_infra SYSRAM reset */
	}
	__asm__ volatile("dsb sy" ::: "memory");
	write_control(0x1804b070UL, 0x04000000u);                       /* CONN2AP EMI path */
	write_control(0x1804b074UL, 0x43ffffffu);
	write_control(0x18053820UL, read_status(0x18011020UL));         /* D-die efuse into SYSRAM */
	write_control(0x18000050UL, 0x0u);                              /* SYSRAM / external memory HW controls */
	write_control(0x18000054UL, 0x3u);
	write_control(0x18000070UL, 0x0u);
	write_control(0x18000074UL, 0x1u);
	lw_set_mask(0x18000000UL, 0x494e0000u, 0xffff0040u);

	write_control(LW_AFE + 0x15c, read_status(LW_AFE + 0x15c) & ~(1u << 31));      /* AFE SW patch */
	lw_set_mask(LW_AFE + 0x8, 0x4400u, 0x7700u);

	write_control(LW_AFE + 0x0, read_status(LW_AFE + 0x0) | 1u);    /* WBG RC calibration */
	adie_delay_us(60);
	write_control(LW_AFE + 0x0, read_status(LW_AFE + 0x0) & ~1u);
	write_control(LW_AFE + 0x8, read_status(LW_AFE + 0x8) | (1u << 21));           /* WBG TX calibration */
	adie_delay_us(30);
	write_control(LW_AFE + 0x8, read_status(LW_AFE + 0x8) | (1u << 20));
	adie_delay_us(60);
	write_control(LW_AFE + 0x0, read_status(LW_AFE + 0x0) | (7u << 19));
	adie_delay_us(800);
	write_control(LW_AFE + 0x0, read_status(LW_AFE + 0x0) & ~(7u << 19));
	write_control(LW_AFE + 0x8, read_status(LW_AFE + 0x8) & ~(3u << 20));

	lw_set_mask(LW_AFE + 0xf4, 0x03140521u, 0x7fff7fffu);            /* PLL, 26 MHz crystal */
	lw_set_mask(LW_AFE + 0x4, 0x00030047u, 0x000300cfu);
	lw_set_mask(LW_AFE + 0xc, 0x00068000u, 0x00078000u);
	printf("LAPIS WIFI COLD: conn_infra set up (D-die efuse %08x); the bring-up goes on from here\n",
	    read_status(0x18053820UL));
	log_consys_pmic("clock buffer after the cold power-on");
	return 1;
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
	if (!lw_conninfra_cold_on()) {
		printf("LAPIS WIFI COLD: conn_infra did not come up from cold: the bring-up is tried anyway\n");
	}
	lw_bringup(0, 1);
	printf("LAPIS WIFI: bring-up returned without the radio (see above)\n");
out:
	(void)thread_terminate(current_thread());
	thread_block(THREAD_CONTINUE_NULL);
}

/* lapis_bt.c waits for conn_infra, which this brings up */
int lapis_wifi_is_up(void);
int
lapis_wifi_is_up(void)
{
	return lw_up;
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
	if (PE_parse_boot_argn("lapiswifi_wide", &value, sizeof(value))) {
		lw_wide = value != 0;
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

int lapis_wifi_is_up(void);
int
lapis_wifi_is_up(void)
{
	return 0;
}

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

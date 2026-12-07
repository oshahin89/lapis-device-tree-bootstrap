/*
 * Lapis Bluetooth for the hakios xnu-12377 kernel (iOS 27 track; device/xnu27-patches/apply.py 21), step B2/B3 of
 * device/lapis_bt_plan.md: the MT6878's BGFSYS (Bluetooth's MCU in CONNSYS, MT6631 A-die) powered on as Android's
 * bt_drv_6878 does, and its BEIF transport (a pair of byte rings in the CONNSYS EMI reservation LK fills) tried with
 * the first packets. Nothing is published to bluetoothd yet: this only says, in the log, how far the controller comes.
 *
 * Android's sources: MiCode MTK_kernel_modules (lapis-v-oss) connectivity/bt/mt66xx: include/btif/platform_6878.h
 * (bgfsys_power_on, CFG_BT_ATF_SUPPORT 0: plain register writes) and btif/btmtk_beif.c (beif_reset, beif_send_data,
 * beif_data_consummer). Register bases from Android's device tree, bt@18800000: BGF 0x18800000, conn_infra RGU
 * 0x18000000, CFG 0x18001000, HOST_CSR 0x18060000, BGF info 0x18812000. BEIF at 0x869a0000 (EMI + 0xba0000), 32 KB,
 * as Android's kernel log of a BT-on says (device/captures/lapis_bt_android_toggle_2026-12-07.txt).
 *
 * It runs once the Wi-Fi has brought conn_infra up (lapis_wifi_is_up), and keeps conn_infra awake for Bluetooth
 * (CONN_INFRA_WAKEUP_BT) from then on. Each step is said BEFORE it is done and the log is flushed: a hang leaves the
 * step it hung in as the last line. Boot-arg lapisbt=1.
 *
 * B4 (k103, lapisbt=2): the controller handed to hakios's Darwin side (bsd/dev/board/bt_host.c, include/board/bt.h):
 * BEIF is a byte stream, so packets are put back together from their H4 headers (k97: HCI_Reset's Command Complete
 * came in two reads); the firmware's own WMT events (0xe4) are kept from bluetoothd; the controller is given the
 * address the device tree says (/chosen mac-address-bluetooth0, which the service "bluetooth" says too) by MediaTek's
 * 0xfc1a, never printed.
 */
#include <kern/clock.h>
#include <kern/thread.h>
#include <kern/sched_prim.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>
#include <libkern/libkern.h>
#include <sys/errno.h>
#include <pexpert/device_tree.h>
#include <sys/board/bt.h>

extern vm_offset_t ml_io_map(vm_offset_t, vm_size_t);
extern kern_return_t thread_terminate(thread_t);
extern void lapis_log_flush_now(void);
extern int lapis_wifi_is_up(void);

void hakios_lapis_bt_init(void);

#define LB_SAY(...) do { printf(__VA_ARGS__); lapis_log_flush_now(); } while (0)

/* ---- the windows ---- */
static struct {
	uint64_t pa, size;
	vm_offset_t va;
} lb_maps[] = {
	{ 0x18000000, 0x2000 },         /* conn_infra RGU (+0x0000) and CFG (+0x1000) */
	{ 0x1803f000, 0x1000 },         /* BGF MCU IRQ: MCUCIRQ, SW IRQ status/reset */
	{ 0x18023000, 0x1000 },         /* BGF MCU debug: PC (+0xa00), dbg sel (+0xa04) */
	{ 0x18060000, 0x1000 },         /* conn_host_csr_top */
	{ 0x18800000, 0x1000 },         /* BGFSYS */
	{ 0x18812000, 0x1000 },         /* BGFSYS info */
	{ 0x18820000, 0x1000 },         /* BGF MCUSYS delay chain */
	{ 0x869a0000, 0x8000 },         /* BEIF in the CONNSYS EMI reservation */
	{ 0x18053000, 0x1000 },         /* conn_infra SYSRAM: the software fields at +0x800 (k102) */
	{ 0x86948000, 0x1000 },         /* EMI + 0xb48024: where the BT firmware's version string is (FW_VERSION_OFFSET) */
};

static vm_offset_t
lb_va(uint64_t pa)
{
	for (unsigned i = 0; i < sizeof(lb_maps) / sizeof(lb_maps[0]); i++) {
		if (pa - lb_maps[i].pa < lb_maps[i].size) {
			return lb_maps[i].va + (vm_offset_t)(pa - lb_maps[i].pa);
		}
	}
	panic("lapis bt: %#llx is not mapped", pa);
}

static uint32_t
rd(uint64_t pa)
{
	return *(volatile uint32_t *)lb_va(pa);
}

static void
wr(uint64_t pa, uint32_t v)
{
	*(volatile uint32_t *)lb_va(pa) = v;
	__builtin_arm_dsb(0xf);
}

static void set_bits(uint64_t pa, uint32_t b) { wr(pa, rd(pa) | b); }
static void clr_bits(uint64_t pa, uint32_t b) { wr(pa, rd(pa) & ~b); }

static void
lb_sleep_ms(unsigned ms)
{
	static int chan;
	uint64_t deadline;

	clock_interval_to_deadline(ms, NSEC_PER_MSEC, &deadline);
	(void)assert_wait_deadline(&chan, THREAD_UNINT, deadline);
	thread_block(THREAD_CONTINUE_NULL);
}

/* ---- registers (platform_6878.h) ---- */
#define RGU                     0x18000000ULL
#define CFG                     0x18001000ULL
#define CSR                     0x18060000ULL
#define BGF                     0x18800000ULL
#define BGF_INFO                0x18812000ULL

#define RGU_BGF_ON_TOP_PWR_CTL  (RGU + 0x0020)
#define RGU_BGF_CPU_SW_RST      (RGU + 0x0124)
#define RGU_BGF_ON_PWR_ACK_ST   (RGU + 0x0414)
#define RGU_BGF_OFF_PWR_ACK_ST  (RGU + 0x0424)
#define CFG_BT_PWRCTLCR0        (CFG + 0x0208)
#define CFG_CONN2BT_SLP_CTL     (CFG + 0x0450)
#define CFG_CONN2BT_SLP_ST      (CFG + 0x0454)
#define CFG_BT2CONN_SLP_CTL     (CFG + 0x0460)
#define CFG_BT2CONN_SLP_ST      (CFG + 0x0464)
#define CSR_WAKEUP_BT           (CSR + 0x01a8)
#define CSR_PWR_STATES          (CSR + 0x0a10)
#define CSR_BGF_IRQ_STAT        (CSR + 0x0034)
#define CSR_BGF_IRQ_STAT2       (CSR + 0x003c)
#define CSR_MCU_PC              (CSR + 0x022c)
#define CSR_BGF_MONFLG_ON_OUT   (CSR + 0x0c00)
#define CSR_HOSTCSR2BGF_DBG_SEL (CSR + 0x0c04)
#define BGF_MCCR                (BGF + 0x0100)
#define BGF_MCCR_SET            (BGF + 0x0104)
#define BGF_SW_DBG_CTL          (BGF + 0x016c)
#define BGF_IP_VERSION          (BGF_INFO + 0x0000)
#define BGF_HCLK_FRZ_WIN        (BGF_INFO + 0x0100)
#define BGF_MCUSYS_DLY_CHAIN    0x18820284ULL
#define BGF_MCU_DBG             0x18023a00ULL           /* +0: MCU PC, +4: debug select */
#define BGF_MCUCIRQ             0x1803f00cULL
#define BGF_SW_IRQ_STATUS       0x1803f010ULL
#define BGF_SW_IRQ_RESET        0x1803f014ULL

#define BEIF_PA                 0x869a0000ULL
#define BEIF_SIZE               0x8000u

static int
poll(const char *what, uint64_t pa, uint32_t mask, uint32_t want)
{
	uint32_t v = 0;

	for (int i = 0; i < 100; i++) {
		v = rd(pa) & mask;
		if (v == want) {
			return 0;
		}
		delay(500);
	}
	LB_SAY("LAPIS BT: %s: %#llx & %#x is %#x, not %#x (gave up)\n", what, pa, mask, v, want);
	return EIO;
}

static void
lb_dump(const char *when)
{
	LB_SAY("LAPIS BT: %s: pwr_states %08x on_ack %08x off_ack %08x cpu_rst %08x bt_pwrctl %08x wakeup %08x "
	    "monflg %08x mcu_pc %08x\n", when, rd(CSR_PWR_STATES), rd(RGU_BGF_ON_PWR_ACK_ST), rd(RGU_BGF_OFF_PWR_ACK_ST),
	    rd(RGU_BGF_CPU_SW_RST), rd(CFG_BT_PWRCTLCR0), rd(CSR_WAKEUP_BT), rd(CSR_BGF_MONFLG_ON_OUT), rd(CSR_MCU_PC));
}

/* conn_infra SYSRAM's software fields (mt6878_consys_reg_offset.h), which conninfra.ko fills */
#define SYSRAM_ADIE_ID          0x18053800ULL
#define SYSRAM_RADIO            0x18053834ULL
#define SYSRAM_CLOCK_TYPE       0x1805383cULL

static void
lb_sysram(const char *when)
{
	LB_SAY("LAPIS BT: SYSRAM %s: adie %08x efuse %08x %08x %08x %08x ddie %08x radio %08x build %08x clock %08x log %08x\n",
	    when, rd(0x18053800ULL), rd(0x18053804ULL), rd(0x18053808ULL), rd(0x1805380cULL), rd(0x18053810ULL),
	    rd(0x18053820ULL), rd(0x18053834ULL), rd(0x18053838ULL), rd(0x1805383cULL), rd(0x18053840ULL));
}

/* bgfsys_power_on of platform_6878.h, CFG_BT_ATF_SUPPORT 0 */
static int
lb_power_on(void)
{
	uint32_t v;

	LB_SAY("LAPIS BT: waking conn_infra for Bluetooth (CONN_INFRA_WAKEUP_BT)\n");
	set_bits(CSR_WAKEUP_BT, 1u);
	delay(200);
	lb_dump("before");
	lb_sysram("before");
	/* which radios are on, as conninfra.ko's subsys_status_update says (bit 0 BT, bit 3 Wi-Fi): k102's cold boot had 0 */
	wr(SYSRAM_RADIO, rd(SYSRAM_RADIO) | (1u << 0) | (1u << 3));
	if (rd(SYSRAM_CLOCK_TYPE) == 0) {
		/*
		 * k101: after an iOS -> iOS restart (conn_infra powered on from cold by lapis_wifi.c, its SYSRAM zeroed) the BGF
		 * MCU stayed in its ROM. conninfra.ko's a_die_cfg and subsys_status_update write these for the firmware: the
		 * clock (1: 26 MHz co-clock), the A-die's chip ID, and which radios are on (bit 0 BT, bit 3 Wi-Fi)
		 */
		wr(SYSRAM_CLOCK_TYPE, 1u);
		if (rd(SYSRAM_ADIE_ID) == 0) {
			wr(SYSRAM_ADIE_ID, 0x66318b01u);
		}
		wr(SYSRAM_RADIO, rd(SYSRAM_RADIO) | (1u << 0) | (1u << 3));
		lb_sysram("set as conninfra.ko would");
	}

	LB_SAY("LAPIS BT: BGF CPU held in reset, BGFSYS_ON_TOP powered\n");
	clr_bits(RGU_BGF_CPU_SW_RST, 1u);
	v = 0x42540080u | (rd(RGU_BGF_ON_TOP_PWR_CTL) & ~(0xffff0000u | 0x80u));
	wr(RGU_BGF_ON_TOP_PWR_CTL, v);
	if (poll("bgfsys_on iso", CSR_PWR_STATES, 0x3u << 18, 1u << 18)) {
		return EIO;
	}
	LB_SAY("LAPIS BT: BT function enabled (BT_PWRCTLCR0)\n");
	set_bits(CFG_BT_PWRCTLCR0, 1u);
	if (poll("bgfsys off top ack_b", RGU_BGF_OFF_PWR_ACK_ST, 1u << 24, 1u << 24) ||
	    poll("bgfsys off top ack_s", RGU_BGF_OFF_PWR_ACK_ST, 1u, 1u)) {
		return EIO;
	}
	LB_SAY("LAPIS BT: sleep protection off (conn2bt rx/tx, bt2conn rx/tx)\n");
	clr_bits(CFG_CONN2BT_SLP_CTL, 1u << 4);
	if (poll("conn2bt rx ack", CFG_CONN2BT_SLP_ST, 1u << 22, 0)) {
		return EIO;
	}
	clr_bits(CFG_CONN2BT_SLP_CTL, 1u << 0);
	if (poll("conn2bt tx ack", CFG_CONN2BT_SLP_ST, 1u << 23, 0)) {
		return EIO;
	}
	clr_bits(CFG_BT2CONN_SLP_CTL, 1u << 4);
	if (poll("bt2conn rx ack", CFG_BT2CONN_SLP_ST, 1u << 22, 0)) {
		return EIO;
	}
	clr_bits(CFG_BT2CONN_SLP_CTL, 1u << 0);
	if (poll("bt2conn tx ack", CFG_BT2CONN_SLP_ST, 1u << 23, 0)) {
		return EIO;
	}
	delay(400);
	v = rd(BGF_IP_VERSION);
	LB_SAY("LAPIS BT: bgfsys version id %08x (Android: 02090000)\n", v);
	if (v != 0x02090000u) {
		return EIO;
	}
	clr_bits(BGF_MCCR, 1u << 31);
	wr(BGF_MCCR_SET, (1u << 4) | (1u << 5) | (1u << 8));
	v = 0x80000u | (rd(BGF_MCUSYS_DLY_CHAIN) & ~(0xfu << 16));
	wr(BGF_MCUSYS_DLY_CHAIN, v);
	set_bits(BGF_HCLK_FRZ_WIN, 1u << 2);
	v = 0x300001u | (rd(CSR_HOSTCSR2BGF_DBG_SEL) & 0xffc00000u);
	wr(CSR_HOSTCSR2BGF_DBG_SEL, v);
	if (poll("conn_infra cmdbt restore (conn_infra_rdy)", CSR_BGF_MONFLG_ON_OUT, 1u << 15, 1u << 15)) {
		return EIO;
	}
	wr(CSR_BGF_IRQ_STAT, 1u);
	wr(CSR_BGF_IRQ_STAT2, 1u);
	LB_SAY("LAPIS BT: BGF CPU released\n");
	set_bits(RGU_BGF_CPU_SW_RST, 1u);
	v = rd(CSR_HOSTCSR2BGF_DBG_SEL) & 0xffc00000u;
	wr(CSR_HOSTCSR2BGF_DBG_SEL, v);
	wr(BGF_MCU_DBG + 4, 0xc0010d2au);
	for (int i = 0; i < 100; i++) {
		uint32_t pc = rd(BGF_MCU_DBG), idle = rd(BGF_SW_DBG_CTL);

		if (i < 6 || idle == 0x1d1eu) {
			LB_SAY("LAPIS BT: MCU pc %08x, sw_dbg_ctl %08x\n", pc, idle);
		}
		if (idle == 0x1d1eu) {
			wr(BGF_SW_IRQ_RESET, rd(BGF_SW_IRQ_RESET) | 1u);
			wr(BGF_SW_IRQ_RESET, rd(BGF_SW_IRQ_RESET) | 2u);
			return 0;
		}
		lb_sleep_ms(5);
	}
	LB_SAY("LAPIS BT: the MCU never reached its idle loop (sw_dbg_ctl %08x, pc %08x)\n", rd(BGF_SW_DBG_CTL),
	    rd(BGF_MCU_DBG));
	lb_dump("after");
	lb_sysram("after");
	{	/* is the firmware in EMI? (btmtk_get_fw_version: EMI + 0xb48024 holds the string's offset in EMI) */
		uint32_t off = rd(0x86948024ULL);
		LB_SAY("LAPIS BT: EMI firmware version offset %08x\n", off);
		if (off != 0 && off < 0xd00000u) {
			volatile char *str = (volatile char *)ml_io_map(0x85e00000ULL + (off & ~0xfffu), 0x2000);
			if (str != NULL) {
				char ver[80];
				for (unsigned i = 0; i < sizeof(ver) - 1; i++) {
					char c = str[(off & 0xfffu) + i];
					ver[i] = (c >= 0x20 && c < 0x7f) ? c : 0;
				}
				ver[sizeof(ver) - 1] = 0;
				LB_SAY("LAPIS BT: EMI firmware version: %s\n", ver);
			}
		}
	}
	return EIO;
}

/* ---- BEIF (btmtk_beif.c) ---- */
struct beif_header {
	uint32_t key, version, host_ctrl_offset, fw_ctrl_offset, h2c_buf_offset, h2c_buf_size, c2h_buf_offset, c2h_buf_size;
};
struct beif_ctrl {
	uint32_t tx_push, rx_pop, dir, mode, burst_size, packet_size, status, guardp;
};
#define BEIF_GUARD      0xdeadbeefu
#define BEIF_GUARD_SIZE 32u

static volatile uint8_t *beif;
static uint32_t h2c_off, h2c_size, c2h_off, c2h_size;

static volatile struct beif_header *hdr(void) { return (volatile struct beif_header *)beif; }
static volatile struct beif_ctrl *host_ctrl(void) { return (volatile struct beif_ctrl *)(beif + sizeof(struct beif_header)); }
static volatile struct beif_ctrl *fw_ctrl(void)
{
	return (volatile struct beif_ctrl *)(beif + sizeof(struct beif_header) + sizeof(struct beif_ctrl));
}

static void
lb_beif_reset(void)
{
	uint32_t size = (BEIF_SIZE - (uint32_t)sizeof(struct beif_header) -
	    ((uint32_t)sizeof(struct beif_ctrl) + BEIF_GUARD_SIZE) * 2) / 2;

	LB_SAY("LAPIS BT: BEIF as found: key %08x version %u host %u fw %u h2c %u+%u c2h %u+%u\n", hdr()->key,
	    hdr()->version, hdr()->host_ctrl_offset, hdr()->fw_ctrl_offset, hdr()->h2c_buf_offset, hdr()->h2c_buf_size,
	    hdr()->c2h_buf_offset, hdr()->c2h_buf_size);
	h2c_off = (uint32_t)(sizeof(struct beif_header) + 2 * sizeof(struct beif_ctrl));
	h2c_size = size;
	c2h_off = h2c_off + h2c_size + BEIF_GUARD_SIZE;
	c2h_size = size;
	hdr()->key = 0x55665566u;
	hdr()->version = 0;
	hdr()->host_ctrl_offset = (uint32_t)sizeof(struct beif_header);
	hdr()->fw_ctrl_offset = (uint32_t)(sizeof(struct beif_header) + sizeof(struct beif_ctrl));
	hdr()->h2c_buf_offset = h2c_off;
	hdr()->h2c_buf_size = h2c_size;
	hdr()->c2h_buf_offset = c2h_off;
	hdr()->c2h_buf_size = c2h_size;
	host_ctrl()->tx_push = 0;
	host_ctrl()->rx_pop = 0;
	host_ctrl()->guardp = BEIF_GUARD;
	fw_ctrl()->tx_push = 0;
	fw_ctrl()->rx_pop = 0;
	fw_ctrl()->guardp = BEIF_GUARD;
	for (uint32_t i = 0; i < h2c_size; i += 4) {
		*(volatile uint32_t *)(beif + h2c_off + i) = 0;
		*(volatile uint32_t *)(beif + c2h_off + i) = 0;
	}
	for (uint32_t i = 0; i < BEIF_GUARD_SIZE; i += 4) {
		*(volatile uint32_t *)(beif + h2c_off + h2c_size + i) = BEIF_GUARD;
		*(volatile uint32_t *)(beif + c2h_off + c2h_size + i) = BEIF_GUARD;
	}
	__builtin_arm_dsb(0xf);
	LB_SAY("LAPIS BT: BEIF reset: buffers of %u bytes (Android: 16304)\n", size);
}

static int
lb_send(const uint8_t *p, uint32_t len)
{
	uint32_t push = host_ctrl()->tx_push, pop = fw_ctrl()->rx_pop;
	uint32_t space = push >= pop ? h2c_size - (push - pop) - 1 : pop - push - 1;

	if (space < len) {
		return ENOSPC;
	}
	for (uint32_t i = 0; i < len; i++) {
		beif[h2c_off + (push + i) % h2c_size] = p[i];
	}
	__builtin_arm_dsb(0xf);
	host_ctrl()->tx_push = (push + len) % h2c_size;
	__builtin_arm_dsb(0xf);
	wr(BGF_MCUCIRQ, 3u);                            /* beif_notify_fw: BGF_BTIF0_WAKEUP_OUT_B */
	return 0;
}

/* whatever the firmware has pushed, up to ROOM bytes, waiting WAIT_MS at most */
static uint32_t
lb_receive(uint8_t *p, uint32_t room, unsigned wait_ms)
{
	for (unsigned t = 0; t <= wait_ms; t++) {
		uint32_t pop = host_ctrl()->rx_pop, push = fw_ctrl()->tx_push, n = 0;

		while (pop != push && n < room) {
			p[n++] = beif[c2h_off + pop];
			pop = (pop + 1) % c2h_size;
		}
		if (n) {
			host_ctrl()->rx_pop = pop;
			__builtin_arm_dsb(0xf);
			return n;
		}
		lb_sleep_ms(1);
	}
	return 0;
}

/* ---- whole H4 packets out of the byte stream ---- */
static uint8_t lb_fifo[4096];
static uint32_t lb_fifo_n;
static unsigned lb_resyncs, lb_wmt_dropped;

/* a whole packet at the FIFO's head: its length; 0: not yet; -1: the first byte is no H4 type */
static int
lb_frame_length(void)
{
	uint32_t need;

	if (lb_fifo_n == 0) {
		return 0;
	}
	switch (lb_fifo[0]) {
	case 0x04:              /* event: code, length */
		if (lb_fifo_n < 3) {
			return 0;
		}
		need = 3u + lb_fifo[2];
		break;
	case 0x02:              /* ACL: handle (2), length (2) */
		if (lb_fifo_n < 5) {
			return 0;
		}
		need = 5u + (lb_fifo[3] | (uint32_t)lb_fifo[4] << 8);
		break;
	case 0x03:              /* SCO: handle (2), length (1) */
		if (lb_fifo_n < 4) {
			return 0;
		}
		need = 4u + lb_fifo[3];
		break;
	case 0x05:              /* ISO: handle (2), length (2, 14 bits) */
		if (lb_fifo_n < 5) {
			return 0;
		}
		need = 5u + ((lb_fifo[3] | (uint32_t)lb_fifo[4] << 8) & 0x3fffu);
		break;
	default:
		return -1;
	}
	if (need > sizeof(lb_fifo)) {
		return -1;
	}
	return lb_fifo_n >= need ? (int)need : 0;
}

/* one whole packet, WAIT_MS at most: its length, 0 when none came */
static int
lb_frame_receive(uint8_t *h4, unsigned room, unsigned wait_ms, bool keep_wmt)
{
	for (unsigned t = 0;; t++) {
		int n;

		if (lb_fifo_n < sizeof(lb_fifo)) {
			lb_fifo_n += lb_receive(lb_fifo + lb_fifo_n, (uint32_t)sizeof(lb_fifo) - lb_fifo_n, 0);
		}
		while ((n = lb_frame_length()) != 0) {
			if (n < 0) {        /* not a packet's start: one byte dropped, the stream found again */
				lb_resyncs++;
				memmove(lb_fifo, lb_fifo + 1, --lb_fifo_n);
				continue;
			}
			bool wmt = lb_fifo[0] == 0x04 && lb_fifo[1] == 0xe4;
			bool fits = (unsigned)n <= room;
			if (fits && (keep_wmt || !wmt)) {
				memcpy(h4, lb_fifo, (size_t)n);
			}
			memmove(lb_fifo, lb_fifo + n, lb_fifo_n - (uint32_t)n);
			lb_fifo_n -= (uint32_t)n;
			if (!fits) {
				continue;
			}
			if (!keep_wmt && wmt) {
				lb_wmt_dropped++;
				continue;
			}
			return n;
		}
		if (t >= wait_ms) {
			return 0;
		}
		lb_sleep_ms(1);
	}
}

static void
lb_exchange(const char *what, const uint8_t *cmd, uint32_t len)
{
	uint8_t in[260];
	char line[3 * 64 + 1];
	uint32_t n;
	int error;

	LB_SAY("LAPIS BT: %s: sending %u bytes\n", what, len);
	error = lb_send(cmd, len);
	if (error) {
		LB_SAY("LAPIS BT: %s: no room (%d)\n", what, error);
		return;
	}
	n = (uint32_t)lb_frame_receive(in, sizeof(in), 1000, true);
	for (uint32_t i = 0; i < n && i < 64; i++) {
		snprintf(line + 3 * i, 4, "%02x ", in[i]);
	}
	if (n == 0) {
		line[0] = '\0';
	}
	LB_SAY("LAPIS BT: %s: %u bytes back%s %s (fw rx_pop %u, tx_push %u; sw irq %08x)\n", what, n, n ? ":" : "", line,
	    fw_ctrl()->rx_pop, fw_ctrl()->tx_push, rd(BGF_SW_IRQ_STATUS));
}

static int lb_mode;

/* bt_host's controller: one whole H4 packet each way */
/*
 * k104 panicked at boot once bluetoothd had our BlueTool's answer, with nothing of it in the log: bluetoothd's first
 * packets each way are said (the type and opcode or event only: a command may carry the address), LB_SAY flushing
 * each to the log at once (k105), so the last line says how far it got.
 */
static unsigned lb_said_out, lb_said_in;

static int
lb_ctrl_send(const uint8_t *h4, unsigned length)
{
	if (lb_said_out < 300) {
		lb_said_out++;
		if (h4[0] == 0x01 && length >= 4) {
			LB_SAY("LAPIS BT: B5: bluetoothd's command %u: opcode %02x%02x, %u bytes\n", lb_said_out, h4[2], h4[1], length);
		} else {
			LB_SAY("LAPIS BT: B5: bluetoothd's packet %u: type %02x, %u bytes\n", lb_said_out, h4[0], length);
		}
	}
	for (unsigned t = 0; t < 200; t++) {
		int e = lb_send(h4, length);
		if (e != ENOSPC) {
			return e;
		}
		lb_sleep_ms(1);         /* the firmware has not taken what is in the ring yet */
	}
	return ENOSPC;
}

static int
lb_ctrl_receive(uint8_t *h4, unsigned room, unsigned wait_ms)
{
	int n = lb_frame_receive(h4, room, wait_ms, false);

	if (n > 0 && lb_said_in < 300) {
		lb_said_in++;
		if (h4[0] == 0x04 && h4[1] == 0x0e && n >= 7) {
			LB_SAY("LAPIS BT: B5: to bluetoothd %u: command complete %02x%02x, status %02x, %d bytes\n", lb_said_in,
			    h4[5], h4[4], h4[6], n);
		} else if (h4[0] == 0x04 && n >= 3) {
			LB_SAY("LAPIS BT: B5: to bluetoothd %u: event %02x, %d bytes\n", lb_said_in, h4[1], n);
		} else {
			LB_SAY("LAPIS BT: B5: to bluetoothd %u: type %02x, %d bytes\n", lb_said_in, h4[0], n);
		}
	}
	return n;
}

static const struct board_bt_controller lb_controller = {
	.name = "the MT6878 BGFSYS controller on BEIF", .send = lb_ctrl_send, .receive = lb_ctrl_receive,
};

/* B4: the address the device tree gives (never printed), then the controller to Darwin */
static void
lb_hand_over(void)
{
	DTEntry chosen;
	void const *value = NULL;
	unsigned int size = 0;

	if (SecureDTLookupEntry(NULL, "/chosen", &chosen) == kSuccess &&
	    SecureDTGetProperty(chosen, "mac-address-bluetooth0", &value, &size) == kSuccess && size >= 6) {
		const uint8_t *a = value;
		/* MediaTek's Write BD_ADDR (0xfc1a): the address little-endian, as HCI carries it */
		uint8_t cmd[10] = { 0x01, 0x1a, 0xfc, 0x06, a[5], a[4], a[3], a[2], a[1], a[0] };
		uint8_t in[64];
		int n;

		(void)lb_send(cmd, sizeof(cmd));
		n = lb_frame_receive(in, sizeof(in), 1000, true);
		LB_SAY("LAPIS BT: B4: the device tree's address given to the controller (0xfc1a): %s, status %02x\n",
		    n >= 7 && in[1] == 0x0e ? "answered" : n > 0 ? "an other answer" : "no answer", n >= 7 ? in[6] : 0xffu);
	} else {
		LB_SAY("LAPIS BT: B4: no /chosen mac-address-bluetooth0: the controller keeps its own address\n");
	}
	int e = board_bt_start(&lb_controller);
	LB_SAY("LAPIS BT: B4: board_bt_start: %d%s\n", e, e == 0 ? " (the controller is Darwin's: bluetoothd may open it)" : "");
	if (e == 0) {
		/* the thread stays for a line now and then: how the stream went */
		for (unsigned minutes = 1;; minutes++) {
			lb_sleep_ms(60000);
			if (minutes <= 5 || minutes % 10 == 0) {
				printf("LAPIS BT: %u min: %u bytes waiting, %u bytes dropped to find a packet start, %u WMT events kept "
				    "from bluetoothd\n", minutes, lb_fifo_n, lb_resyncs, lb_wmt_dropped);
			}
		}
	}
}

static void
lb_thread(void *arg, wait_result_t wr_)
{
	(void)arg; (void)wr_;
	/* the WMT function-on (btmtk _send_wmt_power_cmd): HCI 0xfc6f, WMT dir 1, opcode 6, 2 bytes: BT (0), on */
	static const uint8_t wmt_on[] = { 0x01, 0x6f, 0xfc, 0x06, 0x01, 0x06, 0x02, 0x00, 0x00, 0x01 };
	static const uint8_t hci_reset[] = { 0x01, 0x03, 0x0c, 0x00 };
	static const uint8_t read_version[] = { 0x01, 0x01, 0x10, 0x00 };
	static const uint8_t read_buffer_size[] = { 0x01, 0x05, 0x10, 0x00 };   /* (not Read_BD_ADDR: no address in logs) */
	unsigned waited = 0;

	while (!lapis_wifi_is_up()) {
		if (waited == 120) {
			LB_SAY("LAPIS BT: the Wi-Fi (conn_infra) is not up after 120 s: nothing done\n");
			goto out;
		}
		lb_sleep_ms(1000);
		waited++;
	}
	lb_sleep_ms(2000);
	for (unsigned i = 0; i < sizeof(lb_maps) / sizeof(lb_maps[0]); i++) {
		lb_maps[i].va = ml_io_map((vm_offset_t)lb_maps[i].pa, (vm_size_t)lb_maps[i].size);
		if (!lb_maps[i].va) {
			LB_SAY("LAPIS BT: could not map %#llx\n", lb_maps[i].pa);
			goto out;
		}
	}
	beif = (volatile uint8_t *)lb_va(BEIF_PA);
	LB_SAY("LAPIS BT: B2: powering BGFSYS on (Wi-Fi up %u s ago)\n", 2u);
	if (lb_power_on()) {
		lb_dump("failed");
		LB_SAY("LAPIS BT: B2 FAILED: BGFSYS not on\n");
		goto out;
	}
	lb_dump("on");
	lb_beif_reset();
	lb_exchange("WMT function on", wmt_on, sizeof(wmt_on));
	lb_exchange("HCI_Reset", hci_reset, sizeof(hci_reset));
	lb_exchange("Read_Local_Version", read_version, sizeof(read_version));
	lb_exchange("Read_Buffer_Size", read_buffer_size, sizeof(read_buffer_size));
	LB_SAY("LAPIS BT: B3 done (see the answers above)\n");
	if (lb_mode >= 2) {
		lb_hand_over();
	}
out:
	(void)thread_terminate(current_thread());
	thread_block(THREAD_CONTINUE_NULL);
}

void
hakios_lapis_bt_init(void)
{
	static bool started;
	int enabled = 0;
	thread_t thread;

	if (started) {
		return;
	}
	started = true;
	(void)PE_parse_boot_argn("lapisbt", &enabled, sizeof(enabled));
	if (!enabled) {
		return;
	}
	lb_mode = enabled;
	if (kernel_thread_start(lb_thread, NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
	} else {
		printf("LAPIS BT: thread start failed\n");
	}
}

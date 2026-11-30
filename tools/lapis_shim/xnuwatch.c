/*
 * xnuwatch: see what a hakios xnu-12377 kernel says on lapis, with no serial port and no storage log.
 *
 * The kernel (hakios-xnu-kernel arch/arm64/kernel/loader_return.c) keeps its whole console in
 * loader_log, and publishes two structures its UEFI loader uses:
 *   "XNULDRST" loader_stub_slot { magic, PA of a return stub, checkpoint, PA - VA }: on an early
 *              exception (start.s) or an orderly end the kernel jumps to the stub with
 *              x0 = PA of its log, x1 = length, x2 = reason (1: early exception, x3..x7 = ESR,
 *              ELR, FAR, LR, SP).
 *   "XNULIVE!" loader_live { magic, heartbeat, log, &len, &ring_at, &wrapped, head, ring, ... }:
 *              for a loader that watches from another core.
 *
 * xw_prepare() patches the slot with our stub and finds loader_live. xw_watch() starts cpu1 (PSCI
 * CPU_ON; the kernel runs with cpus=1) which, with the MMU off, cleans the kernel's cache lines to
 * RAM (DC CIVAC is broadcast to the other cores) and draws the heartbeat and the end of the log on
 * the lower part of the panel every few seconds. It also cleans the framebuffer, so the kernel's own
 * console shows even if its mapping is write-back. The stub draws the log and the registers of an
 * early exception on the upper part and parks.
 */
#include <stdint.h>
#include "console.h"
#include "font.h"
#include "xnuwatch.h"
#ifdef LAPIS_DUAL
#include "dual.h"
#include "pstore.h"
#endif

uint64_t xw_dtb;	/* LK's DTB, for the chain back into Android */

#define LIVE_MAGIC	0x214556494c554e58ULL	/* "XNULIVE!" */
#define SLOT_MAGIC	0x545352444c554e58ULL	/* "XNULDRST" */
#define SCALE		2
#define CW		(8 * SCALE)
#define CH		(16 * SCALE)
#define COLS		(FB_W / CW)
#define WATCH_Y0	1300			/* the watcher's panel: from here to the bottom */
#define FIRST_SECS	6
#define EVERY_SECS	4

struct loader_live {
	uint64_t magic, heartbeat;
	uint64_t log, log_len, log_ring_at, log_wrapped;	/* kernel VAs */
	uint64_t log_head, log_ring;
	uint64_t recording, stop, magic2, sound, crumb;
};

static volatile uint64_t *slot;
static volatile struct loader_live *live;
static uint64_t pa_minus_va;
static volatile uint32_t stop_watch;
static uint8_t watch_stack[8192] __attribute__((aligned(16)));
static char tail[6144];

extern char sec_entry[];
extern void xw_return_stub(void);

static void dc_civac(uint64_t a, uint64_t n)
{
	for (uint64_t p = a & ~63ULL; p < a + n; p += 64)
		__asm__ volatile("dc civac, %0" : : "r"(p) : "memory");
	__asm__ volatile("dsb sy" ::: "memory");
}

static uint64_t now_ticks(void)
{
	uint64_t t;
	__asm__ volatile("isb; mrs %0, cntvct_el0" : "=r"(t));
	return t;
}

static uint64_t ticks_per_sec(void)
{
	uint64_t f;
	__asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
	return f ? f : 13000000;
}

static void put(int x, int y, char ch, uint32_t fg, uint32_t bg)
{
	if (ch < 0x20 || ch > 0x7e)
		ch = '?';
	const unsigned char *g = font8x16[ch - 0x20];
	if (x + CW > FB_W || y + CH > FB_H)
		return;
	for (int gy = 0; gy < 16; gy++)
		for (int sy = 0; sy < SCALE; sy++) {
			volatile uint32_t *p = con_fb + (y + gy * SCALE + sy) * (FB_STRIDE / 4) + x;
			for (int gx = 0; gx < 8; gx++) {
				uint32_t c = (g[gy] & (0x80 >> gx)) ? fg : bg;
				for (int sx = 0; sx < SCALE; sx++)
					p[gx * SCALE + sx] = c;
			}
		}
}

static void fill(int y0, int y1, uint32_t bg)
{
	for (int y = y0; y < y1 && y < FB_H; y++) {
		volatile uint32_t *line = con_fb + y * (FB_STRIDE / 4);
		for (int x = 0; x < FB_W; x++)
			line[x] = bg;
	}
}

/* one text line at row y; returns the next row */
static int line(int y, const char *s, uint32_t fg, uint32_t bg)
{
	int col = 0;
	for (; *s && col < COLS; s++, col++)
		put(col * CW, y, *s, fg, bg);
	return y + CH;
}

static char *hex(char *o, uint64_t v, int digits)
{
	for (int i = digits - 1; i >= 0; i--)
		*o++ = "0123456789abcdef"[(v >> (4 * i)) & 0xf];
	*o = 0;
	return o;
}

static char *str(char *o, const char *s)
{
	while (*s)
		*o++ = *s++;
	*o = 0;
	return o;
}

/* draw the last lines of text[0..n) between rows y0 and y1, wrapping long lines */
static void draw_tail(const char *text, uint32_t n, int y0, int y1, uint32_t fg, uint32_t bg)
{
	int rows = (y1 - y0) / CH;
	/* walk back from the end, counting display rows */
	uint32_t start = n;
	int used = 0;
	while (start > 0 && used < rows) {
		uint32_t e = start, b = start;
		if (b > 0 && text[b - 1] == '\n')
			b--, e--;
		while (b > 0 && text[b - 1] != '\n')
			b--;
		int need = (int)((e - b + COLS - 1) / COLS);
		if (need == 0)
			need = 1;
		if (used + need > rows)
			break;
		used += need;
		start = b;
	}
	fill(y0, y1, bg);
	int y = y0, col = 0;
	for (uint32_t i = start; i < n && y + CH <= y1; i++) {
		char c = text[i];
		if (c == '\n' || col == COLS) {
			y += CH;
			col = 0;
			if (c == '\n')
				continue;
		}
		if (y + CH > y1)
			break;
		if (c == '\t')
			c = ' ';
		put(col++ * CW, y, c, fg, bg);
	}
}

void xw_prepare(uint64_t lo, uint64_t hi, uint64_t delta)
{
	pa_minus_va = delta;
	for (volatile uint64_t *q = (volatile uint64_t *)lo; (uint64_t)(uintptr_t)q < hi; q++) {
		if (*q == SLOT_MAGIC && !slot) {
			slot = q;
			q[1] = (uint64_t)(uintptr_t)xw_return_stub;
			q[2] = 0;
			q[3] = delta;
		} else if (*q == LIVE_MAGIC && !live) {
			live = (volatile struct loader_live *)q;
		}
		if (slot && live)
			break;
	}
	__asm__ volatile("dsb sy" ::: "memory");
	con_hex2("XNUWATCH", "slot=", (uint32_t)(uintptr_t)slot, "live=", (uint32_t)(uintptr_t)live);
}

/* byte k of the log counted back from the newest (k = 0), or -1 past the oldest */
static int64_t back_index(uint64_t k, uint64_t len, uint64_t head, uint64_t ring, uint64_t at, int wrapped)
{
	if (len < head)
		return k < len ? (int64_t)(len - 1 - k) : -1;
	uint64_t in_ring = wrapped ? ring : at;
	if (k < in_ring) {
		uint64_t r = (at + ring - 1 - k) % ring;	/* newest ring byte is at - 1 */
		return (int64_t)(head + r);
	}
	k -= in_ring;
	return k < head ? (int64_t)(head - 1 - k) : -1;
}

/* the newest bytes of the kernel's log into tail[], oldest first */
static uint32_t read_tail(uint64_t *len_out)
{
	dc_civac((uint64_t)(uintptr_t)live, sizeof(*live));
	uint64_t log = live->log + pa_minus_va;
	volatile uint32_t *plen = (volatile uint32_t *)(uintptr_t)(live->log_len + pa_minus_va);
	volatile uint32_t *pat = (volatile uint32_t *)(uintptr_t)(live->log_ring_at + pa_minus_va);
	volatile uint8_t *pwr = (volatile uint8_t *)(uintptr_t)(live->log_wrapped + pa_minus_va);
	dc_civac((uint64_t)(uintptr_t)plen, 4);
	dc_civac((uint64_t)(uintptr_t)pat, 4);
	dc_civac((uint64_t)(uintptr_t)pwr, 1);
	uint64_t head = live->log_head, ring = live->log_ring, len = *plen, at = *pat;
	int wrapped = *pwr != 0;
	*len_out = len;
	if (head == 0 || ring == 0 || at >= ring || len > head + ring)
		return 0;
	uint32_t got = 0;
	uint64_t last_line = ~0ULL;
	while (got < sizeof(tail)) {
		int64_t idx = back_index(got, len, head, ring, at, wrapped);
		if (idx < 0)
			break;
		uint64_t a = log + (uint64_t)idx;
		if ((a & ~63ULL) != last_line) {
			last_line = a & ~63ULL;
			dc_civac(last_line, 64);
		}
		tail[sizeof(tail) - 1 - got] = *(volatile char *)(uintptr_t)a;
		got++;
	}
	for (uint32_t i = 0; i < got; i++)
		tail[i] = tail[sizeof(tail) - got + i];
	return got;
}

#define MAGENTA	0xffff00ffU
#define CYAN	0xff00ffffU

/* a strip at the very bottom blinking green/black twice a second while this core waits: alive, and
 * the panel still shows the framebuffer */
static uint64_t blink_next, blink_half;
static int blink_on;

static void blink(void)
{
	uint64_t t = now_ticks();
	if (t < blink_next)
		return;
	blink_next = t + blink_half;
	blink_on = !blink_on;
	fill(FB_H - 160, FB_H, blink_on ? GREEN : 0xff000000U);
}

static void wait_until(uint64_t t)
{
	if (!blink_half)
		blink_half = ticks_per_sec() / 4;
	while (now_ticks() < t && !stop_watch)
		blink();
}

/*
 * Readable without a camera: at 2 s the bottom quarter turns white (this core runs and the panel
 * still shows the framebuffer); at 34 s the upper part turns one colour for the kernel's state,
 * from its heartbeat (every 10 s from early boot) and its log length between 12 s and 34 s:
 *   green   heartbeat went up: the kernel is alive
 *   cyan    no new heartbeat but the log grew
 *   yellow  heartbeat started, then nothing moved: stuck
 *   magenta never a heartbeat, the log does not move: stuck early
 * Then the log's tail is drawn below, as before, every few seconds.
 */
void sec_main(void);
void sec_main(void)
{
	uint64_t f = ticks_per_sec(), t0 = now_ticks();
	char hdr[160];
	wait_until(t0 + 2 * f);
	fill(FB_H * 3 / 4, FB_H, WHITE);
	wait_until(t0 + 12 * f);
	uint64_t len1 = 0, len2 = 0, hb1 = 0, hb2 = 0;
	if (live) {
		read_tail(&len1);
		hb1 = live->heartbeat;
	}
	wait_until(t0 + 34 * f);
	if (live) {
		read_tail(&len2);
		hb2 = live->heartbeat;
	}
	uint32_t c = !live ? RED : hb2 > hb1 ? GREEN : len2 > len1 ? CYAN : hb2 ? YELLOW : MAGENTA;
	fill(0, WATCH_Y0, c);
	uint64_t next = now_ticks();
	while (!stop_watch) {
		wait_until(next);
		if (stop_watch)
			return;
		next += EVERY_SECS * f;
		char *o = str(hdr, "XNUWATCH t=");
		o = hex(o, (now_ticks() - t0) / f, 4);
		if (!live) {
			str(o, "s  no XNULIVE! in the kernel");
			line(WATCH_Y0, hdr, YELLOW, RED);
			continue;
		}
		uint64_t len = 0;
		uint32_t n = read_tail(&len);
		o = str(o, "s hb=");
		o = hex(o, live->heartbeat, 4);
		o = str(o, " crumb=");
		o = hex(o, live->crumb, 4);
		o = str(o, " len=");
		hex(o, len, 6);
		line(WATCH_Y0, hdr, YELLOW, 0xff400000U);
		draw_tail(tail, n, WATCH_Y0 + CH, FB_H * 3 / 4, WHITE, 0xff101010U);
		/* the kernel's own console, should its frame sit in write-back lines */
		dc_civac(FB_BASE, (uint64_t)FB_STRIDE * WATCH_Y0);
	}
}

int64_t xw_watch(void)
{
#ifdef LAPIS_QEMU
	return -1;	/* qemu_shim.py: no EL3 to take the PSCI smc */
#endif
	if (!live) {
		if (slot)
			fill(1900, 2200, RED);
		return -1;	/* not a hakios kernel (the iOS 16 ones): leave cpu1 alone */
	}
	register uint64_t x0 __asm__("x0") = 0xc4000003ULL;	/* PSCI CPU_ON */
	register uint64_t x1 __asm__("x1") = 0x400;		/* cpu4, a big core: the one tcpu woke on lapis */
	register uint64_t x2 __asm__("x2") = (uint64_t)(uintptr_t)sec_entry;
	register uint64_t x3 __asm__("x3") = (uint64_t)(uintptr_t)(watch_stack + sizeof(watch_stack));
	__asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3) : :
	    "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14",
	    "x15", "x16", "x17", "memory");
	int64_t r = (int64_t)x0;
	con_hex("XNUWATCH", (uint64_t)r);
	/* a band to tell without a camera: green ready, yellow cpu1 refused, red no kernel marks */
	fill(1900, 2200, !slot ? RED : r == 0 ? GREEN : YELLOW);
	uint64_t f = ticks_per_sec(), t = now_ticks() + 3 * f;
	while (now_ticks() < t)
		;
	return r;
}

/* called by xw_return_stub with the MMU off, on the shim's stack */
void xw_returned(uint64_t log, uint64_t len, uint64_t reason, uint64_t esr, uint64_t elr,
    uint64_t far, uint64_t lr, uint64_t sp);
void xw_returned(uint64_t log, uint64_t len, uint64_t reason, uint64_t esr, uint64_t elr,
    uint64_t far, uint64_t lr, uint64_t sp)
{
	stop_watch = 1;
	__asm__ volatile("dsb sy" ::: "memory");
	char t[160], *o;
	int y = 0;
	fill(0, WATCH_Y0, 0xff600000U);
	o = str(t, "XNU RETURNED reason=");
	hex(o, reason, 2);
	y = line(y, t, YELLOW, 0xff600000U);
	o = str(t, "ESR="); o = hex(o, esr, 8); o = str(o, " ELR="); hex(o, elr, 16);
	y = line(y, t, WHITE, 0xff600000U);
	o = str(t, "FAR="); o = hex(o, far, 16); o = str(o, " LR="); hex(o, lr, 16);
	y = line(y, t, WHITE, 0xff600000U);
	o = str(t, "SP="); o = hex(o, sp, 16); o = str(o, " log len="); hex(o, len, 6);
	y = line(y, t, WHITE, 0xff600000U);
	/* the log as handed over: the kernel wrote it back to RAM itself */
	uint32_t n = len > sizeof(tail) ? sizeof(tail) : (uint32_t)len;
	for (uint32_t i = 0; i < n; i++)
		tail[i] = *(volatile char *)(uintptr_t)(log + len - n + i);
	draw_tail(tail, n, y, FB_H, WHITE, 0xff200000U);
#ifdef LAPIS_DUAL
	/*
	 * Keep the whole log for Android: the pstore console zone (/sys/fs/pstore/console-ramoops-0),
	 * then Android starts straight from here with no reset, so DRAM keeps it.
	 */
	ps_init();
	ps_puts("lapis: XNU RETURNED reason=");
	ps_hex(reason, 2);
	ps_puts(" esr="); ps_hex(esr, 8);
	ps_puts(" elr="); ps_hex(elr, 16);
	ps_puts(" far="); ps_hex(far, 16);
	ps_puts(" lr="); ps_hex(lr, 16);
	ps_puts(" len="); ps_hex(len, 8);
	ps_puts("\n");
	uint64_t keep = 0x40000 - 0x400;
	uint64_t from = len > keep ? len - keep : 0;
	for (uint64_t i = from; i < len; i++)
		ps_putc(*(volatile char *)(uintptr_t)(log + i));
	ps_puts("\nlapis: end of the returned log\n");
	__asm__ volatile("dsb sy" ::: "memory");
	stop_watch = 0;
	wait_until(now_ticks() + 4 * ticks_per_sec());
	if (xw_dtb)
		dual_chain_android(xw_dtb);
#endif
	for (;;)
		__asm__ volatile("wfe");
}

/*
 * The kernel's way back (loader_stub_slot[1]): MMU on with this page mapped 1:1 (loader_jump), or
 * already off (the early exception vector). Turn it off, take our own stack and vectors, report.
 */
uint8_t stub_stack[8192] __attribute__((aligned(16), used));
extern char vectors[];
__asm__(
	".text\n"
	".balign 64\n"
	".globl xw_return_stub\n"
	"xw_return_stub:\n"
	"  msr daifset, #0xf\n"
	"  mrs x9, sctlr_el1\n"
	"  bic x9, x9, #1\n"			/* M */
	"  bic x9, x9, #4\n"			/* C */
	"  msr sctlr_el1, x9\n"
	"  isb\n"
	"  adrp x9, stub_stack\n"
	"  add x9, x9, :lo12:stub_stack\n"
	"  add x9, x9, #8192\n"
	"  mov sp, x9\n"
	"  adrp x9, vectors\n"
	"  add x9, x9, :lo12:vectors\n"
	"  msr vbar_el1, x9\n"
	"  isb\n"
	"  bl xw_returned\n"
	"1: wfe\n"
	"  b 1b\n");

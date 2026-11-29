#!/usr/bin/env python3
"""Lapis changes to an assembled hakios xnu-12377 tree (device/lapis_ios27_plan.md).

  device/xnu27-patches/apply.py XNU_SRC

Run after hakios kernel/assemble.sh and before kernel/build.sh: assemble.sh --update leaves work done in
the tree as it is, so these edits survive the build's own update. Each edit is a literal anchor in an
Apple or hakios file, applied once (a second run finds its own marker and skips it).

1. fb-normal-nc: the boot framebuffer is LK's scan-out buffer at 0xfd72f000, below the kernel's DRAM
   window (0x140000000). hakios maps the console framebuffer VM_WIMG_WCOMB, which wimg_to_pte makes
   Normal non-cacheable only for DRAM or hakios_normal_nc_lo..hi, and Device memory otherwise. On the
   phone the console's bzero/memcpy (DC ZVA, unaligned stores) then take alignment faults: a black
   screen with no text (QEMU does not enforce this). Register the framebuffer's range before mapping it,
   as iOS 16 patch 0081 mapped it write-combining.
2. line-marks: k1-k6 on the phone end on a black screen with no text, and no other channel reaches us.
   Every line the video console is given goes through vcputc_options (kernel printf and kprintf with
   console_screen=1); count them there, before its gc_enabled check, and draw one square per line in
   the lower third of the screen (green; every 10th red, every 50th yellow), so the number of squares
   names the last line printed (QEMU's log gives the line for each number).
3. tick: k7 reached line 149 ("Waiting on ... IOMedia") but never line 150, which a thread_call prints 1 s
   later: timer interrupts may not reach the kernel on the phone. A thread_call prints "lapis tick N"
   every 2 s from 5 s on; with timers the squares keep growing, without they stay.
4. gic: k8 confirmed it (the squares stopped at 149). hakios's GICv3 setup leaves ICC_CTLR_EL1.EOImode as
   the firmware left it; with EOImode = 1 an EOIR only drops the priority, the timer's first interrupt stays
   active and no other comes (QEMU resets it to 0). Apple's pe_fiq.c, the iOS 16 SWEET port and Linux all
   clear it. Also write the distributor's Non-secure enables the way Linux does (ARE_NS | EnableGrp1A |
   EnableGrp1): LK may leave only ARE_NS set.
"""
import os
import sys

MARK = 'lapis:'


def edit(root, rel, anchor, new, before=True):
    path = os.path.join(root, rel)
    with open(path) as f:
        s = f.read()
    marker = next(l.strip() for l in new.splitlines() if MARK in l)
    if marker in s:
        print(f'apply.py: {rel}: already there')
        return
    if s.count(anchor) != 1:
        sys.exit(f'apply.py: {rel}: anchor found {s.count(anchor)} times: {anchor!r}')
    s = s.replace(anchor, new + anchor if before else anchor + new)
    with open(path, 'w') as f:
        f.write(s)
    print(f'apply.py: {rel}: edited')


def main(root):
    edit(root, 'osfmk/console/video_console.c',
         '\t\t\t\tnewVideoVirt = ml_io_map_unmappable(',
         '\t\t\t\t{\n'
         '\t\t\t\t\t/* lapis: the framebuffer lies outside the DRAM window: Normal non-cacheable, not Device */\n'
         '\t\t\t\t\textern uint64_t hakios_normal_nc_lo, hakios_normal_nc_hi;\n'
         '\t\t\t\t\tif (hakios_normal_nc_hi == 0) {\n'
         '\t\t\t\t\t\thakios_normal_nc_lo = trunc_page(new_vinfo.v_physaddr);\n'
         '\t\t\t\t\t\thakios_normal_nc_hi = round_page(new_vinfo.v_physaddr + newMapSize);\n'
         '\t\t\t\t\t}\n'
         '\t\t\t\t}\n')

    path = os.path.join(root, 'osfmk/console/video_console.c')
    with open(path) as f:
        vc = f.read()
    if 'lapis: line marks' not in vc:
        vc += LINE_MARKS
        with open(path, 'w') as f:
            f.write(vc)
        print('apply.py: osfmk/console/video_console.c: line marks appended')
    edit(root, 'osfmk/console/video_console.c',
         'vcputc_options(char c, __unused bool poll)\n{\n',
         '\tif (c == \'\\n\') {\t/* lapis: line marks, one square per line the video console is given */\n'
         '\t\textern void lapis_line_mark(unsigned int lines);\n'
         '\t\tstatic unsigned int lapis_vc_lines;\n'
         '\t\tlapis_line_mark(++lapis_vc_lines);\n'
         '\t}\n', before=False)

    edit(root, 'osfmk/arm64/gic_v3_irq.c',
         '\t__builtin_arm_wsr64("ICC_AP1R0_EL1", 0);\n',
         '\t{\t/* lapis: the distributor Non-secure enables as Linux writes them: ARE_NS | EnableGrp1A | EnableGrp1 */\n'
         '\t\tuint32_t lapis_ctlr = gic_read32(gicd_base + GICD_CTLR);\n'
         '\t\tif ((lapis_ctlr & 0x13u) != 0x13u) {\n'
         '\t\t\tgic_write32(gicd_base + GICD_CTLR, lapis_ctlr | 0x13u);\n'
         '\t\t\twhile (gic_read32(gicd_base + GICD_CTLR) & GICD_CTLR_RWP) {\n'
         '\t\t\t}\n'
         '\t\t}\n'
         '\t}\n')
    edit(root, 'osfmk/arm64/gic_v3_irq.c',
         '\t__builtin_arm_wsr64("ICC_BPR1_EL1", 0);\n',
         '\t{\t/* lapis: EOImode 0, as pe_fiq.c and Linux set it: an EOI both drops the priority and deactivates */\n'
         '\t\tuint64_t lapis_icc_ctlr = __builtin_arm_rsr64("ICC_CTLR_EL1");\n'
         '\t\t__builtin_arm_wsr64("ICC_CTLR_EL1", lapis_icc_ctlr & ~(uint64_t)0x2);\n'
         '\t}\n', before=False)

    path = os.path.join(root, 'osfmk/arm64/loader_return.c')
    with open(path) as f:
        lr = f.read()
    if 'lapis: tick' not in lr:
        lr += TICK
        with open(path, 'w') as f:
            f.write(lr)
        print('apply.py: osfmk/arm64/loader_return.c: tick appended')


TICK = '''

/* lapis: tick. A line every 2 s from 5 s on, from a delayed thread_call: proof that timers fire. */
static thread_call_t lapis_tick_call;

static void
lapis_tick(__unused thread_call_param_t p0, __unused thread_call_param_t p1)
{
	static unsigned int n;
	uint64_t deadline;

	printf("lapis tick %u\\n", ++n);
	clock_interval_to_deadline(2, NSEC_PER_SEC, &deadline);
	thread_call_enter_delayed(lapis_tick_call, deadline);
}

__startup_func
static void
lapis_tick_init(void)
{
	uint64_t deadline;

	lapis_tick_call = thread_call_allocate(lapis_tick, NULL);
	clock_interval_to_deadline(5, NSEC_PER_SEC, &deadline);
	thread_call_enter_delayed(lapis_tick_call, deadline);
}
STARTUP(EARLY_BOOT, STARTUP_RANK_LAST, lapis_tick_init);
'''


LINE_MARKS = '''

/* lapis: line marks. One square per console line in the lower third of the screen, drawn straight into
 * the console's framebuffer: green, every 10th red, every 50th yellow. */
void lapis_line_mark(unsigned int lines);
void
lapis_line_mark(unsigned int lines)
{
	static unsigned int drawn;
	if (vinfo.v_baseaddr == 0 || vinfo.v_depth < 32 || vinfo.v_width < 64 || vinfo.v_height < 64) {
		return;
	}
	unsigned int stride = vinfo.v_rowbytes / 4, per_row = vinfo.v_width / 24, rows = vinfo.v_height / 3 / 24;
	unsigned int from = (drawn == 0 || lines % 32 == 0) ? 1 : lines;
	if (lines > per_row * rows) {
		lines = per_row * rows;
	}
	for (unsigned int i = from; i <= lines; i++) {
		unsigned int x0 = ((i - 1) % per_row) * 24, y0 = vinfo.v_height * 2 / 3 + ((i - 1) / per_row) * 24;
		uint32_t color = i % 50 == 0 ? 0xffffff00 : i % 10 == 0 ? 0xffff0000 : 0xff00ff00;
		for (unsigned int y = 0; y < 18; y++) {
			volatile uint32_t *row = (volatile uint32_t *)vinfo.v_baseaddr + (y0 + y) * stride + x0;
			for (unsigned int x = 0; x < 18; x++) {
				row[x] = color;
			}
		}
	}
	drawn = lines;
}
'''

if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])

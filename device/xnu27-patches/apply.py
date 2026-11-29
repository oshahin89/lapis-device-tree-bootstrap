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
5. lapis-ufs: iOS 27's system volume on the iosroot partition (LUN 2), read by hakios's own UFSHCI driver
   (ufshc.c) with no UEFI loader behind it. With boot-arg lapis_ufs=1, hakios_ufs_init writes the page the
   loader would (one partition, iosroot, and the offer of an area for the kernel's own transfer list,
   UTRLBA read from the controller: the shim's list, whose slot 0 the shim leaves holding a TEST UNIT
   READY), makes /dev/ufs_iosroot from it as usual, and maps it natively (ufshc_probe, ufshc_set_luns
   LUN 2, switch in) instead of checking the GPT through the loader's mailbox, which nothing serves here.
   Status bands (lapis_band): 0 yellow page written; 1 probe; 2 list in; 3 iosroot's block 0 is HFS+ or APFS.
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

    edit(root, 'bsd/dev/board/ufs.c', 'void\nhakios_ufs_init(void)\n{', LAPIS_UFS_PAGE)
    edit(root, 'bsd/dev/board/ufs.c',
         '\tif (!PE_parse_boot_argn("ufs_shared_pa", &pa, sizeof(pa)) || pa == 0) {\n',
         '\tif (lapis_ufs_requested()) {\t/* lapis: the page is ours to write; no loader serves it */\n'
         '\t\tpa = lapis_ufs_page();\n'
         '\t\tif (pa == 0) {\n'
         '\t\t\treturn;\n'
         '\t\t}\n'
         '\t} else\n')
    edit(root, 'bsd/dev/board/ufs.c',
         '\tcheck = 0;\n\tmemset(ufs_lun, 0xff, sizeof(ufs_lun));\n',
         LAPIS_UFS_NATIVE, before=False)

    path = os.path.join(root, 'osfmk/arm64/loader_return.c')
    with open(path) as f:
        lr = f.read()
    if 'lapis: tick' not in lr:
        lr += TICK
        with open(path, 'w') as f:
            f.write(lr)
        print('apply.py: osfmk/arm64/loader_return.c: tick appended')


# lapis: where iosroot is (Android: /sys/block/sdc/sdc92 start 466255808, size 33554432 512-byte sectors;
# LUN 2 has 4096-byte logical blocks), the controller, and memory outside the kernel's window (the window ends
# at 0x2c0000000, tools/lapis27_mkadt.py; the shim's safe RAM goes on to 0x32df00000) for the page, the
# loader-style buffer and ufshc's own list and command descriptors.
LAPIS_UFS_PAGE = '''
/* ---- lapis: iosroot on LUN 2 through this kernel's own UFS driver, no loader (device/xnu27-patches/apply.py 5) ---- */
#define LAPIS_UFS_PAGE_PA       0x2c0300000ULL
#define LAPIS_UFS_BUFFER_PA     0x2c0400000ULL
#define LAPIS_UFS_BUFFER_SIZE   (256u << 10)
#define LAPIS_UFS_AREA_PA       0x2c0200000ULL
#define LAPIS_UFS_AREA_SIZE     0x10000u
#define LAPIS_UFS_HC_PA         0x112b0000ULL
#define LAPIS_UFS_LUN           2
extern void lapis_band(unsigned int n, uint32_t color);    /* video_console.c, apply.py 2 */
#define LAPIS_GREEN 0xff00ff00u
#define LAPIS_RED   0xffff0000u
#define LAPIS_IOSROOT_FIRST     (466255808ULL / 8)
#define LAPIS_IOSROOT_BLOCKS    (33554432ULL / 8)
static bool lapis_ufs_on;

static bool
lapis_ufs_requested(void)
{
	uint32_t on = 0;

	lapis_ufs_on = PE_parse_boot_argn("lapis_ufs", &on, sizeof(on)) && on != 0;
	return lapis_ufs_on;
}

/* write the page a loader would, with iosroot and the offer of an area; its physical address */
static uint64_t
lapis_ufs_page(void)
{
	volatile struct loader_block *b;
	volatile uint32_t *hc;
	vm_offset_t va;

	/*
	 * The page, the buffer and ufshc's area are RAM outside the kernel's window: VM_WIMG_WCOMB makes them
	 * Normal non-cacheable only inside hakios_normal_nc (else Device, where memchr, strlcpy and bzero fault).
	 * The framebuffer's range (apply.py 1, set earlier by initialize_screen) is widened to take them in.
	 */
	{
		extern uint64_t hakios_normal_nc_lo, hakios_normal_nc_hi;
		if (hakios_normal_nc_lo == 0 || hakios_normal_nc_lo > LAPIS_UFS_AREA_PA) {
			hakios_normal_nc_lo = LAPIS_UFS_AREA_PA;
		}
		if (hakios_normal_nc_hi < LAPIS_UFS_BUFFER_PA + LAPIS_UFS_BUFFER_SIZE) {
			hakios_normal_nc_hi = LAPIS_UFS_BUFFER_PA + LAPIS_UFS_BUFFER_SIZE;
		}
	}
	va = ml_io_map_unmappable((vm_offset_t)LAPIS_UFS_PAGE_PA, UFS_PAGE, VM_WIMG_WCOMB);
	hc = (volatile uint32_t *)ml_io_map(LAPIS_UFS_HC_PA, 0x3000);
	if (va == 0 || hc == NULL) {
		printf("lapis ufs: cannot map the page or the controller\\n");
		return 0;
	}
	b = (volatile struct loader_block *)va;
	for (uint32_t i = 0; i < UFS_PAGE / 8; i++) {   /* (Device memory: no bzero, whose DC ZVA faults there) */
		((volatile uint64_t *)va)[i] = 0;
	}
	b->magic = BLOCK_MAGIC;
	b->version = BLOCK_VERSION;
	b->size = sizeof(struct loader_block);
	b->parts = 2;
	b->buffer_size = LAPIS_UFS_BUFFER_SIZE;
	b->buffer_pa = LAPIS_UFS_BUFFER_PA;
	strlcpy((char *)b->part[0].name, "iosroot", sizeof(b->part[0].name));
	b->part[0].block_size = 4096;
	b->part[0].blocks = LAPIS_IOSROOT_BLOCKS;
	b->part[0].start_lba = LAPIS_IOSROOT_FIRST;
	b->part[0].unit = LAPIS_UFS_LUN;
	b->part[0].lun = LAPIS_UFS_LUN;
	strlcpy((char *)b->part[1].name, "lun2", sizeof(b->part[1].name));
	b->part[1].block_size = 4096;
	b->part[1].blocks = LAPIS_IOSROOT_FIRST + LAPIS_IOSROOT_BLOCKS;
	b->part[1].unit = LAPIS_UFS_LUN;
	b->part[1].lun = LAPIS_UFS_LUN;
	b->part[1].flags = BLOCK_PART_UNIT;
	b->native.hc_pa = LAPIS_UFS_HC_PA;
	b->native.area_pa = LAPIS_UFS_AREA_PA;
	b->native.area_size = LAPIS_UFS_AREA_SIZE;
	b->native.ucd_offset = 32 * 32;
	b->native.ucd_size = 1152;
	b->native.slots = 32;
	b->native.uefi_utrlba = hc[0x50 / 4];   /* the shim's list (UTRLBA, UTRLBAU) */
	b->native.uefi_utrlbau = hc[0x54 / 4];
	__asm__ volatile ("dsb sy" ::: "memory");
	printf("lapis ufs: page at %llx: iosroot LUN %u from block %llu, %llu blocks; the list now in is %08x:%08x\\n",
	    LAPIS_UFS_PAGE_PA, LAPIS_UFS_LUN, LAPIS_IOSROOT_FIRST, LAPIS_IOSROOT_BLOCKS, b->native.uefi_utrlbau, b->native.uefi_utrlba);
	lapis_band(0, 0xffffff00);
	return LAPIS_UFS_PAGE_PA;
}

'''

LAPIS_UFS_NATIVE = '''\tif (lapis_ufs_on && ufs_ready) {\t/* lapis: iosroot through this kernel's own driver, nothing through a loader */
\t\tstruct ufshc_loader offer = {
\t\t\t.hc_pa = ufs_page->native.hc_pa, .area_pa = ufs_page->native.area_pa,
\t\t\t.area_size = ufs_page->native.area_size, .ucd_offset = ufs_page->native.ucd_offset,
\t\t\t.ucd_size = ufs_page->native.ucd_size, .slots = ufs_page->native.slots,
\t\t\t.uefi_lo = ufs_page->native.uefi_utrlba, .uefi_hi = ufs_page->native.uefi_utrlbau,
\t\t\t.take_back = &ufs_page->loader_native.take_back, .list_in = &ufs_page->kernel_native.list_in,
\t\t\t.switched_in = (uint32_t *)&ufs_page->kernel_native.switched_in,
\t\t\t.switched_out = (uint32_t *)&ufs_page->kernel_native.switched_out,
\t\t\t.cnr_at_switch = &ufs_page->kernel_native.cnr_at_switch,
\t\t};

\t\tif (!ufshc_probe(&offer, false)) {
\t\t\tprintf("lapis ufs: ufshc_probe refused the controller: iosroot cannot be read\\n");
\t\t\tlapis_band(1, LAPIS_RED);
\t\t} else {
\t\t\tlapis_band(1, LAPIS_GREEN);
\t\t\tufshc_set_luns(1u << LAPIS_UFS_LUN);
\t\t\tif (ufs_native_in(true) == 0) {
\t\t\t\tufs_lun[0] = LAPIS_UFS_LUN;
\t\t\t\tufs_lun_offset[0] = LAPIS_IOSROOT_FIRST * 4096;
\t\t\t\tufs_native_luns = 1;
\t\t\t\tufs_native_mapped = true;
\t\t\t\tufs_native_on = true;
\t\t\t\tprintf("lapis ufs: /dev/ufs_iosroot is read by this kernel's own driver from LUN %u\\n", LAPIS_UFS_LUN);
\t\t\t\tlapis_band(2, LAPIS_GREEN);
\t\t\t\t{\t/* the partition's first 4 KiB: an HFS+ (H+, the iOS 16 root) or APFS (NXSB at 32) volume header */
\t\t\t\t\tuint8_t *blk = kalloc_data(4096, Z_WAITOK);
\t\t\t\t\tint e = blk == NULL ? ENOMEM : ufshc_read(LAPIS_UFS_LUN, LAPIS_IOSROOT_FIRST * 4096, blk, 4096);
\t\t\t\t\tbool hfs = e == 0 && blk[1024] == 'H' && (blk[1025] == '+' || blk[1025] == 'X');
\t\t\t\t\tbool apfs = e == 0 && memcmp(blk + 32, "NXSB", 4) == 0;
\t\t\t\t\tprintf("lapis ufs: iosroot block 0: read %d, %s\\n", e, hfs ? "HFS+" : apfs ? "APFS" : "neither HFS+ nor APFS");
\t\t\t\t\tlapis_band(3, hfs || apfs ? LAPIS_GREEN : LAPIS_RED);
\t\t\t\t\tif (blk != NULL) {
\t\t\t\t\t\tkfree_data(blk, 4096);
\t\t\t\t\t}
\t\t\t\t}
\t\t\t} else {
\t\t\t\tprintf("lapis ufs: this kernel's list did not go in\\n");
\t\t\t\tlapis_band(2, LAPIS_RED);
\t\t\t}
\t\t}
\t\treturn;
\t}
'''


TICK = '''

/* lapis: tick. A line every 2 s from 5 s on, from a delayed thread_call: proof that timers fire. */
static thread_call_t lapis_tick_call;

static void
lapis_tick(__unused thread_call_param_t p0, __unused thread_call_param_t p1)
{
	static unsigned int n;
	uint64_t deadline;

	extern void lapis_band_redraw(void);

	printf("lapis tick %u\\n", ++n);
	lapis_band_redraw();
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

/* lapis: a status band n (0..7) across the screen, 60 rows high, from row 200 + 90 n: readable without text */
static uint32_t lapis_band_color[8];
void lapis_band(unsigned int n, uint32_t color);
void lapis_band_redraw(void);
void
lapis_band(unsigned int n, uint32_t color)
{
	if (n > 7) {
		return;
	}
	lapis_band_color[n] = color;    /* kept: the tick paints them again over the scrolling text */
	if (vinfo.v_baseaddr == 0 || vinfo.v_depth < 32) {
		return;
	}
	unsigned int stride = vinfo.v_rowbytes / 4, y0 = 200 + 90 * n;
	for (unsigned int y = y0; y < y0 + 60 && y < vinfo.v_height; y++) {
		volatile uint32_t *row = (volatile uint32_t *)vinfo.v_baseaddr + y * stride;
		for (unsigned int x = 0; x < vinfo.v_width; x++) {
			row[x] = color;
		}
	}
}

void
lapis_band_redraw(void)
{
	for (unsigned int n = 0; n < 8; n++) {
		if (lapis_band_color[n] != 0) {
			lapis_band(n, lapis_band_color[n]);
		}
	}
}
'''

if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])

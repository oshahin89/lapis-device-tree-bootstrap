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
6. sweetlog: the console in the iOS 16 SWEETLOG format at the end of iosroot (its last 1025 blocks: a header,
   then a 4 MiB ring), read from Android as before (dd ... skip=26213375 count=1025 since iosroot is 100 GiB, sweet-log.py). Every
   character the video console is given goes into a ring here (vcputc_options); a thread writes the header
   and the blocks that changed every 2 s. ufshc's whitelist takes one exception: WRITE(10) to LUN 2 wholly
   inside those 1025 blocks (ufshc_write_log); every other write is refused as before.
   Bands: 4 green once a flush has gone through / red after a failure; 5 the failure: magenta EPERM (refused),
   blue ENXIO (list not in), red EIO (device error), yellow EINVAL, white ETIMEDOUT, grey other.
"""
import os
import json
import subprocess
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
    elif 'no hardware address into the log' not in vc:
        m = LINE_MARKS.index('void\nlapis_log_putc(char ch)\n{')
        n = LINE_MARKS.index('\n}\n', LINE_MARKS.index('no hardware address into the log')) + 3
        if 'void\nlapis_log_putc(char ch)\n{' in vc:
            # An older assembled tree already has the ring function; replace it with the privacy-safe version.
            a = vc.index('void\nlapis_log_putc(char ch)\n{')
            b = vc.index('\n}\n', a) + 3
            vc = vc[:a] + LINE_MARKS[m:n] + vc[b:]
        else:
            # A tree with line marks but no status-band/ring support needs the remaining helper block.
            a = LINE_MARKS.index('/* lapis: a status band')
            vc += LINE_MARKS[a:] + '\n'
        with open(path, 'w') as f:
            f.write(vc)
        print('apply.py: osfmk/console/video_console.c: lapis_log_putc keeps hardware addresses out')
    # the sweetlog ring takes what the console is given, before disableConsoleOutput: SpringBoard turns the
    # video console off, and a hook in vcputc_options saw nothing after that (k18's log ended at the lock screen)
    edit(root, 'osfmk/console/serial_console.c',
         'console_write(char *str, int size)\n{\n',
         '\t{\t/* lapis: every character into the ring the sweetlog writer saves (apply.py 6) */\n'
         '\t\textern void lapis_log_putc(char ch);\n'
         '\t\tfor (int lapis_i = 0; str != NULL && lapis_i < size; lapis_i++) {\n'
         '\t\t\tlapis_log_putc(str[lapis_i]);\n'
         '\t\t}\n'
         '\t}\n', before=False)
    edit(root, 'osfmk/console/serial_console.c',
         'console_write_unbuffered(char c)\n{\n',
         '\t{\t/* lapis: into the sweetlog ring too (apply.py 6) */\n'
         '\t\textern void lapis_log_putc(char ch);\n'
         '\t\tlapis_log_putc(c);\n'
         '\t}\n', before=False)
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

    edit(root, 'bsd/dev/board/ufshc.c', 'static const char *\nhc_refusal(', LAPIS_LOG_WHITELIST)
    edit(root, 'bsd/dev/board/ufshc.c', '\tuint32_t dd = dw0 & UTRD_DD_MASK;\n',
         '\tif (lapis_log_write_ok(upiu, dw0)) {\t/* lapis: the sweetlog area alone (apply.py 6) */\n'
         '\t\treturn NULL;\n'
         '\t}\n', before=False)
    # 7: the proof's first TEST UNIT READY after the reset answers CHECK CONDITION, UNIT ATTENTION (sense key 6,
    # asc 29: a reset occurred), response 01, in this kernel's own list (k15's pstore log, 2026-11-30): the
    # controller did run it from this list. The UNIT ATTENTION is cleared by that answer: ask again.
    edit(root, 'bsd/dev/board/ufshc.c',
         '\tocs = s->utrd[2] & 0xff;\n\thc_proofs++;\n',
         '\tfor (int lapis_try = 0; lapis_try < 4 && e == EIO && (s->utrd[2] & 0xff) == OCS_SUCCESS &&\n'
         '\t    (((volatile const uint8_t *)s->ucd)[UCD_RESPONSE] & 0x3f) == UPIU_RESPONSE &&\n'
         '\t    (((volatile const uint8_t *)s->ucd)[UCD_RESPONSE + 34 + 2] & 0x0f) == 6; lapis_try++) {\n'
         '\t\t/* lapis: UNIT ATTENTION came back in this list: TEST UNIT READY again (apply.py 7) */\n'
         '\t\thc_say("ufs: native: lapis: the proof came back with UNIT ATTENTION in this list: TEST UNIT READY again\\n");\n'
         '\t\thc_make_tur(&c, (uint8_t)__builtin_ctz(hc_lun_mask), SLOT_PROOF);\n'
         '\t\te = hc_place(s, &c, 0);\n'
         '\t\tif (e == 0) {\n'
         '\t\t\te = hc_ring(s);\n'
         '\t\t}\n'
         '\t\tif (e == 0) {\n'
         '\t\t\te = hc_complete(s, "the proof\'s TEST UNIT READY", true);\n'
         '\t\t}\n'
         '\t}\n')
    path = os.path.join(root, 'bsd/dev/board/ufshc.c')
    with open(path) as f:
        hc = f.read()
    if 'lapis: ufshc_write_log' not in hc:
        hc += LAPIS_LOG_WRITE
        with open(path, 'w') as f:
            f.write(hc)
        print('apply.py: bsd/dev/board/ufshc.c: ufshc_write_log appended')

    # 8: the NT38771 touch screen (lapis_touch/lapis_touch.c, the iOS 16 driver feeding /dev/hakios-touch), its
    # report parser (device/nt38771_*), and the TianMa firmware it loads (device/novatek_ts_fw_tm_hyperos4.bin,
    # already in this repository), as a header. Started from touch_controller_init with boot-arg lapisnt=1.
    lapis_touch(root)

    # 20: the Wi-Fi (lapis_touch/lapis_wifi.c, boot-arg lapiswifi=1): the shim's bring-up that first completed a scan,
    # made a kernel file by tools/lapis_wifi_port.py (lapis_touch/lapis_wifi_bringup.c), then scans for Settings
    # through hakios's station side and en0 as a radio. The device's own data (NVRAM, PHY and power tables captured
    # from its Android) stays out of git, in device/xnu27-patches/lapis_wifi_private; without it the driver says so.
    lapis_wifi(root)
    # 21: Bluetooth (lapis_touch/lapis_bt.c, boot-arg lapisbt=1): BGFSYS on and the BEIF transport's first packets,
    # once the Wi-Fi has conn_infra up (device/lapis_bt_plan.md B2/B3)
    lapis_bt(root)
    # 23: resource-map-only modem inventory (no MMIO, DMA, clock, or SMEM access).
    lapis_modem_inventory(root)
    # 22: /private/var kept between boots (hakios's var_store, boot-args ufs_write=1 var_store=1): iosroot again as
    # "darwin", writes only into the store area past the system image (iosroot's blocks 2091520..3145728)
    lapis_var_store(root)

    # 11: the panel's brightness on lapis (boot-arg lapisbl=1): hakios's backlight (the slider, automatic brightness,
    # the display's power) with its "dcs" backend sent through the MediaTek DSI0 instead of a Qualcomm controller --
    # DCS long write 0x51 <hi> <lo> (14 bits) by VM_CMD in the video stream's front porch, as tools/lapis_shim/tbl.c
    # proved (device/lapis_next_session.md). No clock of the display block is looked at or touched.
    bl = 'bsd/dev/board/backlight.c'
    edit(root, bl, 'enum bl_backend { BL_NONE, BL_DCS, BL_SOFT };\n', LAPIS_BL_DECL, before=False)
    edit(root, bl, '\tif (mode == 0) {\n\t\tprofile.backend = BL_NONE;',
         '\t{\t/* lapis: MediaTek DSI0, DCS 0x51 by VM_CMD (apply.py 11) */\n'
         '\t\tuint32_t lapis_bl = 0;\n'
         '\t\tif (PE_parse_boot_argn("lapisbl", &lapis_bl, sizeof(lapis_bl)) && lapis_bl != 0) {\n'
         '\t\t\tlapis_mtk = true;\n'
         '\t\t\tmode = 2;\n'
         '\t\t\tprofile.backend = BL_DCS;\n'
         '\t\t\tprofile.dsi = LAPIS_DSI0;\n'
         '\t\t\tprofile.gcc = profile.dispcc = 1;\t/* (not used: no clock is looked at on lapis) */\n'
         '\t\t\tprofile.raw_min = 16;\n'
         '\t\t\tprofile.raw_max = 4095;\n'
         '\t\t\tprofile.raw_restore = 0x639;\t/* what LK leaves */\n'
         '\t\t\tprofile.bytes = 2;\n'
         '\t\t\tprofile.little_endian = false;\n'
         '\t\t\tprofile.video_mode = true;\n'
         '\t\t}\n'
         '\t}\n')
    edit(root, bl, 'static bool\ndcs_start(void)\n', LAPIS_BL_SEND)
    # k75: brightness still does not follow the slider (k26 on): which half fails -- Darwin's writes or the panel's
    # commands -- to the log, and a test the eye sees (boot-arg lapisbl_test=1: ~45 s after boot 4 s dim, 4 s full).
    edit(root, bl, '\tbl_poke();\n\treturn 0;\n}\n\nSYSCTL_PROC(_hw_backlight, OID_AUTO, level',
         '\t{\t/* lapis: who sets what (apply.py 11) */\n'
         '\t\tstatic unsigned said;\n'
         '\t\tchar who[32];\n'
         '\n'
         '\t\tif (said++ < 60) {\n'
         '\t\t\tproc_selfname(who, sizeof(who));\n'
         '\t\t\tprintf("backlight: %s sets %s to %u\\n", who, arg1 == &user_level ? "level" : arg1 == &automatic ? "auto" :\n'
         '\t\t\t    arg1 == &power ? "power" : arg1 == &ambient_mlx ? "ambient" : "?", value);\n'
         '\t\t}\n'
         '\t}\n')
    edit(root, bl, '\twr(dsi + LAPIS_VM_CMD_CON, LAPIS_VM_CMD_IDLE);\n\treturn done;\n',
         '\t{\t/* lapis: what the panel said (apply.py 11) */\n'
         '\t\tstatic unsigned sent, failed;\n'
         '\n'
         '\t\tif (done ? sent++ < 12 : failed++ < 12) {\n'
         '\t\t\tprintf("backlight: lapis: raw %u (0x51 %02x %02x) %s, INTSTA %#x MODE %#x\\n", raw, (raw >> 8) & 0xff, raw & 0xff,\n'
         '\t\t\t    done ? "taken" : "NOT taken in 100 ms", rd(dsi + LAPIS_DSI_INTSTA), rd(dsi + LAPIS_DSI_MODE));\n'
         '\t\t}\n'
         '\t}\n')
    edit(root, bl, '\nvoid\nhakios_backlight_init(void)\n',
         '\n/* lapis: boot-arg lapisbl_test=1, a test the eye sees: dim, full, back (apply.py 11) */\n'
         '#include <kern/thread_call.h>\n'
         'static thread_call_t lapis_bl_test_call;\n'
         'static uint32_t lapis_bl_test_was;\n'
         '\n'
         'static void\n'
         'lapis_bl_test(__unused thread_call_param_t unused, thread_call_param_t stage_in)\n'
         '{\n'
         '\tuintptr_t stage = (uintptr_t)stage_in;\n'
         '\tuint64_t deadline;\n'
         '\n'
         '\tif (stage == 0) {\n'
         '\t\tlapis_bl_test_was = user_level;\n'
         '\t\tautomatic = 0;\t/* (automatic ignores the level) */\n'
         '\t}\n'
         '\tuser_level = stage == 0 ? 50 : stage == 1 ? 1000 : lapis_bl_test_was;\n'
         '\tprintf("backlight: lapis test %lu: level %u\\n", (unsigned long)stage, user_level);\n'
         '\tbl_poke();\n'
         '\tif (stage < 2) {\n'
         '\t\tclock_interval_to_deadline(4, NSEC_PER_SEC, &deadline);\n'
         '\t\tthread_call_enter1_delayed(lapis_bl_test_call, (thread_call_param_t)(stage + 1), deadline);\n'
         '\t}\n'
         '}\n')
    # k76: the panel takes every 0x51 (the test went unseen: backboardd had switched to automatic, which ignores the
    # level), and Darwin 27 never writes hw.backlight.level: its slider (BKSDisplayBrightnessSet -> CoreBrightness ->
    # CA::WindowServer::IOMFBDisplay::swap_brightness) ends in IOMobileFramebuffer's kern_SwapSetBrightness, which
    # keeps a double at the framebuffer object's 0x376 and a flag at 0x36c -- in the swap request (selector 5, 0x6e0
    # bytes from object + 0x18) at 0x35e and 0x354. MiniIOMobileFramebuffer hands that number here: a level of its own,
    # by hand (0..1 as the slider's fraction; above 1, nits, 500 = full until the log says what Darwin sends).
    edit(root, bl, '/* ---- sysctl hw.backlight ------------------------------------------------------------------------ */\n',
         '/* lapis: the brightness Darwin 27 puts in its swaps, a double\'s bits (MiniIOMobileFramebuffer, apply.py 11) */\n'
         'void hakios_backlight_lapis_swap(uint64_t bits);\n'
         '\n'
         'static uint64_t\n'
         'lapis_double_milli(uint64_t bits)\n'
         '{\n'
         '\tint exponent = (int)((bits >> 52) & 0x7ff) - 1075;\n'
         '\tuint64_t mantissa = (bits & ((1ULL << 52) - 1)) | (1ULL << 52);\n'
         '\n'
         '\tif ((bits >> 63) != 0 || ((bits >> 52) & 0x7ff) == 0 || ((bits >> 52) & 0x7ff) == 0x7ff) {\n'
         '\t\treturn 0;\t/* (negative, zero or tiny, not a number) */\n'
         '\t}\n'
         '\tif (exponent >= 0) {\n'
         '\t\treturn UINT32_MAX;\t/* (2^52 and more) */\n'
         '\t}\n'
         '\treturn -exponent >= 64 ? 0 : (mantissa * 1000) >> -exponent;\n'
         '}\n'
         '\n'
         'void\n'
         'hakios_backlight_lapis_swap(uint64_t bits)\n'
         '{\n'
         '\tstatic uint64_t last = ~0ULL;\n'
         '\tstatic unsigned said;\n'
         '\tuint64_t milli;\n'
         '\tuint32_t level;\n'
         '\n'
         '\tif (bits == last || profile.backend == BL_NONE) {\n'
         '\t\treturn;\n'
         '\t}\n'
         '\tlast = bits;\n'
         '\tmilli = lapis_double_milli(bits);\n'
         '\tlevel = milli <= 1000 ? (uint32_t)milli : milli >= 500000 ? 1000 : (uint32_t)(milli / 500);\n'
         '\tif (said++ < 60) {\n'
         '\t\tprintf("backlight: lapis: Darwin\'s swap brightness %llu.%03llu (%#llx): level %u\\n", milli / 1000, milli % 1000,\n'
         '\t\t    bits, level);\n'
         '\t}\n'
         '\tif (automatic) {\n'
         '\t\t/* k168: the light sensor works (lapis_keys.c): a slider move while automatic moves the curve, as on an iPhone */\n'
         '\t\tauto_offset = (int32_t)level - (int32_t)bl_auto_level(ambient_mlx);\n'
         '\t} else {\n'
         '\t\tuser_level = level;\n'
         '\t}\n'
         '\tbl_poke();\n'
         '}\n'
         '\n')
    fbk = 'iokit/Kernel/MiniIOMobileFramebuffer.cpp'
    edit(root, fbk, '#define SWAP26_SHIFT            0x48                    /* ... with these fields that much further on */\n',
         '#define LAPIS_SWAP27_SIZE       0x6e0\t/* lapis: Darwin 27\'s request, with the brightness in it (apply.py 11) */\n'
         '#define LAPIS_SWAP27_BRIGHT_SET 0x354\n'
         '#define LAPIS_SWAP27_BRIGHTNESS 0x35e\t/* a double, unaligned */\n'
         'extern "C" void hakios_backlight_lapis_swap(uint64_t bits);\n', before=False)
    edit(root, fbk, '\t\tif (args->structureInputSize >= SWAP26_SIZE) {\n',
         '\t\tif (args->structureInputSize >= LAPIS_SWAP27_SIZE) {\t/* lapis: the slider\'s brightness (apply.py 11) */\n'
         '\t\t\tconst uint8_t * in27 = (const uint8_t *) args->structureInput;\n'
         '\n'
         '\t\t\tif (in27[LAPIS_SWAP27_BRIGHT_SET] != 0) {\n'
         '\t\t\t\tuint64_t bits;\n'
         '\n'
         '\t\t\t\tmemcpy(&bits, in27 + LAPIS_SWAP27_BRIGHTNESS, sizeof(bits));\n'
         '\t\t\t\thakios_backlight_lapis_swap(bits);\n'
         '\t\t\t}\n'
         '\t\t}\n')
    edit(root, fbk, '\tswitch (selector) {\n\tcase kFBMethodGetDisplaySize:',
         '\t{\t/* lapis: where the slider goes -- every other call with its bytes, and what changes in a swap\'s tail (apply.py 11) */\n'
         '\t\tstatic uint8_t lapis_fbt[128];\n'
         '\t\tstatic uint8_t lapis_tail[LAPIS_SWAP27_SIZE - 0x300];\n'
         '\t\tstatic bool lapis_tail_seen;\n'
         '\t\tstatic uint32_t lapis_tail_logs;\n'
         '\t\tconst uint8_t * b = (const uint8_t *) args->structureInput;\n'
         '\t\tchar who[32] = "?";\n'
         '\n'
         '\t\tproc_selfname(who, sizeof(who));\n'
         '\t\tif (selector < 128 && selector != kFBMethodSwapBegin && selector != kFBMethodSwapEnd &&\n'
         '\t\t    selector != kFBMethodSwapWait && selector != kFBMethodGetCurrentAbsoluteTime && lapis_fbt[selector] < 80) {\n'
         '\t\t\tuint8_t z[16] = { 0 };\n'
         '\t\t\tuint32_t n = args->structureInputSize < 16 ? args->structureInputSize : 16;\n'
         '\n'
         '\t\t\tlapis_fbt[selector]++;\n'
         '\t\t\tif (b != NULL && n != 0) {\n'
         '\t\t\t\tmemcpy(z, b, n);\n'
         '\t\t\t}\n'
         '\t\t\tprintf("MiniIOMobileFramebuffer: lapis: %s sel %u [%#llx %#llx %#llx] in %u: %02x%02x%02x%02x %02x%02x%02x%02x "\n'
         '\t\t\t    "%02x%02x%02x%02x %02x%02x%02x%02x\\n", who, selector,\n'
         '\t\t\t    args->scalarInputCount > 0 ? args->scalarInput[0] : 0, args->scalarInputCount > 1 ? args->scalarInput[1] : 0,\n'
         '\t\t\t    args->scalarInputCount > 2 ? args->scalarInput[2] : 0, args->structureInputSize,\n'
         '\t\t\t    z[0], z[1], z[2], z[3], z[4], z[5], z[6], z[7], z[8], z[9], z[10], z[11], z[12], z[13], z[14], z[15]);\n'
         '\t\t}\n'
         '\t\tif (selector == kFBMethodSwapEnd && b != NULL && args->structureInputSize >= LAPIS_SWAP27_SIZE) {\n'
         '\t\t\tif (lapis_tail_seen && lapis_tail_logs < 120 && memcmp(lapis_tail, b + 0x300, sizeof(lapis_tail)) != 0) {\n'
         '\t\t\t\tuint32_t shown = 0;\n'
         '\n'
         '\t\t\t\tlapis_tail_logs++;\n'
         '\t\t\t\tfor (uint32_t i = 0; i < sizeof(lapis_tail) && shown < 12; i++) {\n'
         '\t\t\t\t\tif (lapis_tail[i] != b[0x300 + i]) {\n'
         '\t\t\t\t\t\tprintf("MiniIOMobileFramebuffer: lapis: %s swap tail %#x: %02x -> %02x\\n", who, 0x300 + i,\n'
         '\t\t\t\t\t\t    lapis_tail[i], b[0x300 + i]);\n'
         '\t\t\t\t\t\tshown++;\n'
         '\t\t\t\t\t}\n'
         '\t\t\t\t}\n'
         '\t\t\t}\n'
         '\t\t\tmemcpy(lapis_tail, b + 0x300, sizeof(lapis_tail));\n'
         '\t\t\tlapis_tail_seen = true;\n'
         '\t\t}\n'
         '\t}\n'
         '\n')
    edit(root, bl, '\tif (kernel_thread_start(bl_thread, NULL, &thread) == KERN_SUCCESS) {\n',
         '\t{\t/* lapis: the test the eye sees (apply.py 11) */\n'
         '\t\tuint32_t test = 0;\n'
         '\t\tuint64_t deadline;\n'
         '\n'
         '\t\tif (PE_parse_boot_argn("lapisbl_test", &test, sizeof(test)) && test != 0) {\n'
         '\t\t\tlapis_bl_test_call = thread_call_allocate(lapis_bl_test, NULL);\n'
         '\t\t\tclock_interval_to_deadline(45, NSEC_PER_SEC, &deadline);\n'
         '\t\t\tthread_call_enter1_delayed(lapis_bl_test_call, (thread_call_param_t)0, deadline);\n'
         '\t\t}\n'
         '\t}\n')
    edit(root, bl, 'dcs_start(void)\n{\n\tuint32_t version, control;\n\n',
         '\tif (lapis_mtk) {\t/* lapis: only DSI0, which must be in video mode (apply.py 11) */\n'
         '\t\tdsi = ml_io_map(profile.dsi, 0x1000);\n'
         '\t\tif (dsi == 0 || (rd(dsi + LAPIS_DSI_MODE) & 3) == 0) {\n'
         '\t\t\tsay("backlight: lapis: DSI0 at %#x is not in video mode: nothing done\\n", profile.dsi);\n'
         '\t\t\treturn false;\n'
         '\t\t}\n'
         '\t\tsay("backlight: lapis: DSI0 at %#x, video mode %#x, vm_cmd_con %#x\\n", profile.dsi,\n'
         '\t\t    rd(dsi + LAPIS_DSI_MODE), rd(dsi + LAPIS_VM_CMD_CON));\n'
         '\t\treturn true;\n'
         '\t}\n', before=False)
    edit(root, bl, '\tbool sent, error;\n\tuint64_t began = now_us();\n',
         '\tif (lapis_mtk) {\t/* lapis: MediaTek VM_CMD (apply.py 11) */\n'
         '\t\treturn lapis_mtk_send(raw);\n'
         '\t}\n', before=False)

    path = os.path.join(root, 'osfmk/arm64/loader_return.c')
    with open(path) as f:
        lr = f.read()
    if 'lapis: tick' not in lr:
        lr += TICK
        with open(path, 'w') as f:
            f.write(lr)
        print('apply.py: osfmk/arm64/loader_return.c: tick appended')


# lapis: where iosroot is (Android: /sys/block/sdc/sdc92 start 290095040, size 209715200 512-byte sectors since
# 2026-12-07, 100 GiB grown backwards over userdata's tail; it was start 466255808, size 33554432, 16 GiB;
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
#define LAPIS_IOSROOT_FIRST     (290095040ULL / 8)
#define LAPIS_IOSROOT_BLOCKS    (209715200ULL / 8)
static bool lapis_ufs_on;

/* lapis: the sweetlog writer (apply.py 6): header at the area's first block, the 4 MiB ring after it */
#define LAPIS_LOG_FIRST         (LAPIS_IOSROOT_BLOCKS - 1025ULL + LAPIS_IOSROOT_FIRST)
#define LAPIS_LOG_RING_BLOCKS   1024u
extern char lapis_log_ring[];
extern volatile uint64_t lapis_log_total;
extern int ufshc_write_log(uint32_t lba, const uint8_t *src, uint32_t blocks);

static void
lapis_log_writer(__unused void *arg, __unused wait_result_t wr)
{
	const uint64_t size = (uint64_t)LAPIS_LOG_RING_BLOCKS * 4096;
	uint8_t *buf = kalloc_data(64 * 4096, Z_WAITOK);
	uint64_t done = 0, seq = 0;
	int failed = 0;

	if (buf == NULL) {
		return;
	}
	for (;;) {
		uint64_t total = lapis_log_total;

		if (total != done && failed < 5) {
			uint64_t from = total - done > size ? total - size : done;
			uint32_t first = (uint32_t)((from % size) / 4096);
			uint32_t count = (uint32_t)(((from % 4096) + (total - from) + 4095) / 4096);
			int e = 0;

			if (count > LAPIS_LOG_RING_BLOCKS) {
				count = LAPIS_LOG_RING_BLOCKS;
			}
			for (uint32_t i = 0; i < count && e == 0;) {
				uint32_t at = (first + i) % LAPIS_LOG_RING_BLOCKS, n = count - i;

				if (n > 64) {
					n = 64;
				}
				if (n > LAPIS_LOG_RING_BLOCKS - at) {
					n = LAPIS_LOG_RING_BLOCKS - at;
				}
				memcpy(buf, lapis_log_ring + (uint64_t)at * 4096, (size_t)n * 4096);
				e = ufshc_write_log((uint32_t)(LAPIS_LOG_FIRST + 1 + at), buf, n);
				i += n;
			}
			if (e == 0) {
				bzero(buf, 4096);
				memcpy(buf, "SWEETLOG", 8);
				*(uint32_t *)(buf + 8) = 1;
				*(uint32_t *)(buf + 12) = (uint32_t)size;
				*(uint64_t *)(buf + 16) = total;
				*(uint64_t *)(buf + 24) = ++seq;
				e = ufshc_write_log((uint32_t)LAPIS_LOG_FIRST, buf, 1);
			}
			/* band 4: green once a flush has gone through, red after a failure; band 5: the failure's kind */
			{	/* (only when it changes: drawn at every flush, it showed over iOS's screen every 2 s) */
				static int band4 = -1;
				if (band4 != (e == 0)) {
					band4 = e == 0;
					lapis_band(4, e == 0 ? LAPIS_GREEN : LAPIS_RED);
				}
			}
			if (e != 0) {
				lapis_band(5, e == EPERM ? 0xffff00ffu : e == ENXIO ? 0xff0000ffu : e == EIO ? LAPIS_RED :
				    e == EINVAL ? 0xffffff00u : e == ETIMEDOUT ? 0xffffffffu : 0xff808080u);
				printf("lapis log: a sweetlog write failed: %d\\n", e);
				/* k12, k13: no write landed and no screen was readable; a panic stops on this, with the
				 * driver's own reason (REFUSED ..., OCS/sense ...) on the lines just above it */
				uint32_t keep_going = 0;
				if (!PE_parse_boot_argn("lapis_log_soft", &keep_going, sizeof(keep_going)) || keep_going == 0) {
					panic("lapis log: the first sweetlog write failed with %d (EPERM 1: refused, ENXIO 6: list not "
					    "in, EIO 5: device error, EINVAL 22, ETIMEDOUT 60)", e);
				}
			}
			if (e == 0) {
				done = total;
				failed = 0;
			} else if (++failed == 5) {
				printf("lapis log: the sweetlog area could not be written (%d): given up\\n", e);
			}
		}
		IOSleep(2000);
	}
}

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
\t\t\t\t{\t/* the console into the sweetlog area every 2 s (apply.py 6) */
\t\t\t\t\tthread_t th;
\t\t\t\t\tif (kernel_thread_start(lapis_log_writer, NULL, &th) == KERN_SUCCESS) {
\t\t\t\t\t\tthread_deallocate(th);
\t\t\t\t\t}
\t\t\t\t}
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


LAPIS_LOG_WHITELIST = '''/*
 * lapis: one exception to the whitelist (device/xnu27-patches/apply.py 6): WRITE(10) to LUN 2 wholly inside
 * the sweetlog area, the last 1025 blocks of iosroot (290095040 / 8 + 26213375 on); nothing else is written.
 */
#define LAPIS_LOG_LUN           2
#define LAPIS_LOG_AREA_FIRST    (290095040ULL / 8 + 26213375ULL)
#define LAPIS_LOG_AREA_BLOCKS   1025u

static bool
lapis_log_write_ok(const uint8_t *upiu, uint32_t dw0)
{
	const uint8_t *cdb = upiu + 16;
	uint64_t lba = (uint64_t)cdb[2] << 24 | (uint64_t)cdb[3] << 16 | (uint64_t)cdb[4] << 8 | cdb[5];
	uint64_t blocks = (uint64_t)cdb[7] << 8 | cdb[8];
	uint64_t expected = (uint64_t)upiu[12] << 24 | (uint64_t)upiu[13] << 16 | (uint64_t)upiu[14] << 8 | upiu[15];

	return (dw0 & UTRD_DD_MASK) == UTRD_DD_OUT && (dw0 & UTRD_CT_MASK) == UTRD_CT_UFS &&
	       (upiu[0] & 0x3f) == UPIU_COMMAND && upiu[1] == UPIU_FLAG_WRITE && upiu[2] == LAPIS_LOG_LUN &&
	       (upiu[4] & 0x0f) == 0 && cdb[0] == 0x2a && blocks != 0 && expected == blocks * BLOCK &&
	       lba >= LAPIS_LOG_AREA_FIRST && lba + blocks <= LAPIS_LOG_AREA_FIRST + LAPIS_LOG_AREA_BLOCKS;
}

'''

LAPIS_LOG_WRITE = '''

/* lapis: ufshc_write_log. One WRITE(10) of whole blocks into the sweetlog area, synchronously; the whitelist
 * (lapis_log_write_ok) refuses it anywhere else. */
int ufshc_write_log(uint32_t lba, const uint8_t *src, uint32_t blocks);
int
ufshc_write_log(uint32_t lba, const uint8_t *src, uint32_t blocks)
{
	uint32_t bytes = blocks * BLOCK;
	struct hc_slot *s;
	struct hc_cmd c;
	int e;

	if (!hc_usable || !hc_in || hc_dead || hc_closed) {
		return ENXIO;
	}
	if (blocks == 0 || bytes > hc_slot_buffer) {
		return EINVAL;
	}
	s = hc_take(true);
	if (s == NULL) {
		return ENXIO;
	}
	memcpy(s->data, src, bytes);
	FlushPoC_DcacheRegion((vm_offset_t)s->data, bytes);
	bzero(&c, sizeof(c));
	c.upiu[0] = UPIU_COMMAND;
	c.upiu[1] = UPIU_FLAG_WRITE;
	c.upiu[2] = LAPIS_LOG_LUN;
	c.upiu[3] = (uint8_t)s->number;
	c.upiu[12] = (uint8_t)(bytes >> 24);
	c.upiu[13] = (uint8_t)(bytes >> 16);
	c.upiu[14] = (uint8_t)(bytes >> 8);
	c.upiu[15] = (uint8_t)bytes;
	c.upiu[16] = 0x2a;                      /* WRITE(10) */
	c.upiu[17] = 0x08;                      /* FUA: on the medium before the answer, not in the device's cache
	                                         * (the lock-screen boot's flushes were lost to a long Power press) */
	c.upiu[18] = (uint8_t)(lba >> 24);
	c.upiu[19] = (uint8_t)(lba >> 16);
	c.upiu[20] = (uint8_t)(lba >> 8);
	c.upiu[21] = (uint8_t)lba;
	c.upiu[23] = (uint8_t)(blocks >> 8);
	c.upiu[24] = (uint8_t)blocks;
	c.dw0 = UTRD_CT_UFS | UTRD_DD_OUT;
	e = hc_place(s, &c, bytes);
	if (e == 0) {
		e = hc_ring(s);
	}
	if (e == 0) {
		e = hc_complete(s, "the sweetlog write", false);
	}
	if (e != ETIMEDOUT) {
		hc_give(s);
	}
	return e;
}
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

/* lapis: the console as a 4 MiB ring for the sweetlog writer (bsd/dev/board/ufs.c, apply.py 6) */
#define LAPIS_LOG_RING (4u << 20)
char lapis_log_ring[LAPIS_LOG_RING];
volatile uint64_t lapis_log_total;
void lapis_log_putc(char ch);
void
lapis_log_putc(char ch)
{
	if (ch == '\\r' || ch == 0) {
		return;
	}
	lapis_log_ring[lapis_log_total % LAPIS_LOG_RING] = ch;
	lapis_log_total++;
	/* no hardware address into the log (k104): a just-finished "hh:hh:hh:hh:hh:hh" has its digits made 'x' */
	if (lapis_log_total >= 17 && ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F'))) {
		uint64_t at = lapis_log_total - 17;
		int i;

		for (i = 0; i < 17; i++) {
			char c = lapis_log_ring[(at + i) % LAPIS_LOG_RING];
			bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');

			if ((i % 3 == 2) ? c != ':' : !hex) {
				break;
			}
		}
		if (i == 17) {
			for (i = 0; i < 17; i++) {
				if (i % 3 != 2) {
					lapis_log_ring[(at + i) % LAPIS_LOG_RING] = 'x';
				}
			}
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

LAPIS_BL_DECL = '''
/*
 * lapis: the panel's brightness through the MediaTek DSI0 (device/xnu27-patches/apply.py 11, boot-arg lapisbl=1):
 * DCS long write 0x51 <hi> <lo> by VM_CMD, sent in the vertical front porch while the video stream runs (the stock
 * mediatek-drm mtk_dsi_vm_cmdq path with mt6878's offsets, proven by tools/lapis_shim/tbl.c).
 */
#define LAPIS_DSI0              0x1401a000u
#define LAPIS_DSI_START         0x00u
#define LAPIS_DSI_INTSTA        0x0cu
#define LAPIS_DSI_MODE          0x14u
#define LAPIS_VM_CMD_CON        0x200u
#define LAPIS_VM_CMD_DATA0      0x208u
#define LAPIS_VM_CMD_START      (1u << 16)
#define LAPIS_VM_CMD_DONE       (1u << 5)
#define LAPIS_VM_CMD_IDLE       0x21u           /* VM_CMD_EN | TS_VFP_EN, as LK leaves it */
static bool lapis_mtk;
static bool lapis_mtk_send(uint32_t raw);
'''

LAPIS_BL_SEND = '''
/* lapis: DCS 0x51 <hi> <lo> through DSI0's VM_CMD (apply.py 11); false if the panel did not take it within 100 ms */
static bool
lapis_mtk_send(uint32_t raw)
{
	bool done = false;

	if (dsi == 0 || (rd(dsi + LAPIS_DSI_MODE) & 3) == 0) {
		return false;
	}
	wr(dsi + LAPIS_VM_CMD_DATA0, 0x51u | ((raw >> 8) & 0xffu) << 8 | (raw & 0xffu) << 16);
	wr(dsi + LAPIS_VM_CMD_CON, 0x39u << 8 | 3u << 16 | (1u << 1) | LAPIS_VM_CMD_IDLE);
	wr(dsi + LAPIS_DSI_INTSTA, rd(dsi + LAPIS_DSI_INTSTA) & ~LAPIS_VM_CMD_DONE);
	wr(dsi + LAPIS_DSI_START, rd(dsi + LAPIS_DSI_START) & ~LAPIS_VM_CMD_START);
	wr(dsi + LAPIS_DSI_START, rd(dsi + LAPIS_DSI_START) | LAPIS_VM_CMD_START);
	for (unsigned i = 0; i < 10000 && !done; i++) {        /* ~100 ms: several frames */
		done = (rd(dsi + LAPIS_DSI_INTSTA) & LAPIS_VM_CMD_DONE) != 0;
		if (!done) {
			delay(10);
		}
	}
	wr(dsi + LAPIS_DSI_START, rd(dsi + LAPIS_DSI_START) & ~LAPIS_VM_CMD_START);
	wr(dsi + LAPIS_DSI_INTSTA, rd(dsi + LAPIS_DSI_INTSTA) & ~LAPIS_VM_CMD_DONE);
	wr(dsi + LAPIS_VM_CMD_CON, LAPIS_VM_CMD_IDLE);
	return done;
}
'''

NVT_FW_SHA256 = 'df22cff3490d1aa50a5cde5b2476fdf75daae90f768dca867db620b3eee965d0'


LAPIS_WIFI_PRIVATE = ('wifi_phy_probe_data.h', 'wifi_nvram_probe_data.h', 'wifi_rf_policy_probe_data.h',
                      'wifi_stock_rrm.h', 'wifi_stock_scan_features.h')
LAPIS_WIFI_SHARED = ('wifi_android_lps.h', 'wifi_android_blocks.h')


def lapis_bt(root):
    import shutil
    here = os.path.dirname(os.path.abspath(__file__))
    shutil.copyfile(os.path.join(here, 'lapis_touch/lapis_bt.c'), os.path.join(root, 'bsd/dev/board/lapis_bt.c'))
    edit(root, 'bsd/conf/files', 'bsd/dev/board/lapis_wifi.c\tstandard\n',
         '# lapis: Bluetooth (apply.py 21)\n'
         'bsd/dev/board/lapis_bt.c\tstandard\n', before=False)
    edit(root, 'bsd/dev/board/drivers.c', '\t\thakios_lapis_wifi_init();\n',
         '\t\textern void hakios_lapis_bt_init(void);\t/* lapis: Bluetooth, apply.py 21, boot-arg lapisbt=1 */\n'
         '\t\thakios_lapis_bt_init();\n', before=False)
    # k106: bluetoothd (27.2.1) aborted ~every 20 s at AssertFail "ByteStream_NumReadBytesAvail(*pBs) >= 4" in
    # _BCM_ProprietaryLocalFeaturesEventParser: its vendor command 0xfdda (0xfc00 | 0x1da) reads 4 bytes after the status,
    # and bt_host answered none (k107)
    edit(root, 'bsd/dev/board/bt_hci.h',
         '\t\t} else if (op == 0xfd48) {\n',
         '\t\t} else if (op == 0xfdda) {\t/* lapis: Read Proprietary Local Features: a 32-bit mask, none (k107) */\n'
         '\t\t\tdata = 4;\n')
    # k107: bluetoothd still restarts every ~20 s (FirmwareErrorCount), 15 s after its 38th packet, with 7 commands a
    # session answered by bt_host itself and none of them in the log: those are said too, opcode and length (k108)
    edit(root, 'bsd/dev/board/bt_host.c',
         '\t\t\t\tanswered_here++;\n',
         '\t\t\t\tif (answered_here < 80 && n >= 3) {\t/* lapis: which, in the log (k108) */\n'
         '\t\t\t\t\tsay("LAPIS BT: B5: bt_host answered %02x%02x itself (%d bytes in, %d back)\\n", to_controller[2], to_controller[1], n, length);\n'
         '\t\t\t\t}\n')
    # k108: the last command before the stall was a 0xfce2 of 11 parameter bytes: its sub-command said too (k109)
    edit(root, 'bsd/dev/board/bt_host.c',
         '\t\t\t\tanswered_here++;\n',
         '\t\t\t\tif (answered_here < 80 && n >= 6 && to_controller[1] == 0xe2 && to_controller[2] == 0xfc) {\t/* lapis: fce2 sub (k109) */\n'
         '\t\t\t\t\tsay("LAPIS BT: B5: fce2 sub-command %02x, next byte %02x\\n", to_controller[4], to_controller[5]);\n'
         '\t\t\t\t}\n')
    # k109 (bluetoothd's own log): after "Sending: BD_VSC_OLYMPIC_SET_EXT_SCAN_LIMITS" (0xfce2 sub 0x2c) it waited 15 s,
    # then "Sending FWError ... 223", "Notifying BT Firmware Crashed" and a restart. That answer goes through
    # _BCM_ByteStreamEventParser, which wants at least 2 bytes after the status ("Invalid data size") and calls nothing
    # back with fewer: 0x2c is answered with 2, the sub-command first (k110)
    # k110: next stall at BD_VSC_OLYMPIC_COUNTRY_CODE_SELECTION (sub 0x13), the same parser. bluetoothd's fce2 senders that
    # hand it _BCM_ByteStreamEventParser: 0x13 0x15 0x2c 0x2e 0x2f 0x31 0x36 0x39 0x3d 0x40 0x42 0x48 (0x15 and 0x36 have their
    # 16 already): the others all get 2 bytes (k111)
    edit(root, 'bsd/dev/board/bt_hci.h',
         '\t\t} else if (op == 0xfce2) {\n',
         '\t\t} else if (op == 0xfce2 && (sub == 0x13 || sub == 0x2c || sub == 0x2e || sub == 0x2f || sub == 0x31 || sub == 0x39 ||\n'
         '\t\t    sub == 0x3d || sub == 0x40 || sub == 0x42 || sub == 0x48)) {\t/* lapis: _BCM_ByteStreamEventParser\'s: 2 bytes, the sub first (k111) */\n'
         '\t\t\tdata = 2;\n'
         '\t\t\tfirst = sub;\n')
    # k111: bluetoothd's stack started, Bluetooth "On", LE scans begun; then BD_VSC_LE_META_LPCORE_GET_STATS (0xfe3b),
    # answered done with no data, stalled it. Its parser (_BCM_LEMetaGetLPCoreStatistics's) reads a long record on success
    # but on a failed status says "EnhancedProfilingStats VSC failed" and calls back with zeros: so it fails, Unknown HCI
    # Command (k112)
    edit(root, 'bsd/dev/board/bt_hci.h',
         '\tif ((op >> 10) != 0x3f || !(quirks & BT_Q_VENDOR)) {\n',
         '\tif (op == 0xfe3b && (quirks & BT_Q_VENDOR)) {\t/* lapis: LPCore statistics: done, 40 bytes of zeros (k116) */\n'
         '\t\treturn bt_command_complete(event, room, op, 40, -1);\n'
         '\t}\n')
    # k115: still "Scan stopped improperly", right after 0xfe3b answered failed: the scan's start reads the LPCore
    # statistics and a failure stops it. The parser reads ten 32-bit numbers (40 bytes), then more only when 2 or more
    # bytes are left (fewer than it reads: abort, the k111 stall): done with 40 bytes of zeros (k116)
    # k112: next stall at BD_VSC_MATCHTABLE_CONFIG (0xfe2c), one at a time no more: of bluetoothd's 615 vendor command
    # senders, 581 hand a parser that looks at the status first and, when it failed, reads no data and calls back (logs
    # "status %!"). So a vendor command is answered done only when it is one seen to work that way (k106-k112 logs, and the
    # X6826B's): fce2 (by sub), fdfd, fff2, fdda, fce9, fd47, fd0e, fd1b, fd48, fc01; every other fails, Unknown HCI
    # Command (k113)
    # k113: 0xfe37 (0xfc00 | 0x237, _BCM_OlympicLESetScanParametersMultiCore) failed made "Scan stopped improperly ... --
    # restart": the scan's parameters, answered done again (k114)
    # k114: then 0xfe29 (_BCM_OlympicLESetScanEnable) failed, the same restart: done too (k115). bluetoothd 27 scans with
    # these two Broadcom commands, not HCI's, so the controller does not scan yet: their parameters are said (no address is
    # in them), to put them into LE Set Extended Scan Parameters/Enable next
    edit(root, 'bsd/dev/board/bt_host.c',
         '\t\t\t\tanswered_here++;\n',
         '\t\t\t\tif (n >= 4 && to_controller[2] == 0xfe && (to_controller[1] == 0x37 || to_controller[1] == 0x29)) {\t/* lapis: scan (k115) */\n'
         '\t\t\t\t\tstatic unsigned lapis_scan_said;\n'
         '\t\t\t\t\tchar lapis_hex[3 * 24 + 1] = "";\n'
         '\n'
         '\t\t\t\t\tfor (int i = 4; i < n && i < 28; i++) {\n'
         '\t\t\t\t\t\tsnprintf(lapis_hex + 3 * (i - 4), 4, "%02x ", to_controller[i]);\n'
         '\t\t\t\t\t}\n'
         '\t\t\t\t\tif (lapis_scan_said++ < 60) {\n'
         '\t\t\t\t\t\tsay("LAPIS BT: B5: scan %s: %s\\n", to_controller[1] == 0x37 ? "parameters (fe37)" : "enable (fe29)", lapis_hex);\n'
         '\t\t\t\t\t}\n'
         '\t\t\t\t}\n')
    edit(root, 'bsd/dev/board/bt_hci.h',
         '\t{\n\t\tuint8_t sub = n >= 5 ? c[4] : 0;\n',
         '\tif (op != 0xfce2 && op != 0xfdfd && op != 0xfff2 && op != 0xfdda && op != 0xfce9 && op != 0xfd47 && op != 0xfd0e &&\n'
         '\t    op != 0xfd1b && op != 0xfd48 && op != 0xfc01 && op != 0xfe37 && op != 0xfe29) {\t/* lapis: any other vendor command fails (k113) */\n'
         '\t\tunsigned length = bt_command_complete(event, room, op, 0, -1);\n'
         '\n'
         '\t\tif (length != 0) {\n'
         '\t\t\tevent[6] = 0x01;\n'
         '\t\t}\n'
         '\t\treturn length;\n'
         '\t}\n')
    # k104 panicked at boot with BlueTool swapped and nothing of it in the log: the swap is flushed to the log as it
    # happens (k105), so the log says whether bluetool was reached
    edit(root, 'bsd/kern/kern_exec.c',
         '\t\t\tprintf("exec: %s run from %s (exec_swap)\\n", excpath, colon + 1);\n',
         '\t\t\t{\t/* lapis: into the sweetlog now (k105) */\n'
         '\t\t\t\textern void lapis_log_flush_now(void);\n'
         '\t\t\t\tlapis_log_flush_now();\n'
         '\t\t\t}\n', before=False)
    # the service's line printed the Bluetooth address: not into the logs (k103)
    path = os.path.join(root, 'iokit/Kernel/BoardBluetooth.cpp')
    with open(path) as f:
        bb = f.read()
    if 'lapis: no address in the log' not in bb:
        a = bb.index('\tIOLog("bt: service \\"bluetooth\\" registered (address')
        b = bb.index('\n', bb.index(');', a))
        bb = bb[:a] + '\tIOLog("bt: service \\"bluetooth\\" registered (transport H4BC)\\n");\t/* lapis: no address in the log */' + bb[b:]
        with open(path, 'w') as f:
            f.write(bb)
        print('apply.py: iokit/Kernel/BoardBluetooth.cpp: the address kept out of the log')


# 22: the data volume between boots. hakios's var_store (init/var_store.c, in /hakios/bin) packs /private/var into
# /dev/rufs_darwin from byte 8 GiB (two 2 GiB slots) and its boot state at block 2091520; init unpacks it at boot
# with var_store=1. On lapis "darwin" is iosroot again (LUN 2): the system image ends at block 1091007 and the
# sweetlog area begins at 4193279, so blocks 2091520..3145728 are free. Since iosroot is 100 GiB (2026-12-07) the system
# image may be up to 24 GiB: "darwin" now begins 24 GiB (6291456 blocks) into iosroot, and the store's blocks are
# that much further on; the sweetlog is iosroot's last 1025 blocks (26213375 on). Writes go through this kernel's own driver
# (ufshc_write_log, FUA) and ufshc's whitelist takes WRITE(10) inside that range and the sweetlog's alone.
LAPIS_VS_DEFS = """
/* lapis: the store area of iosroot for var_store (apply.py 22) */
#define LAPIS_VS_PART_FIRST     (290095040ULL / 8 + 6291456ULL)
#define LAPIS_VS_FIRST          2091520ULL
#define LAPIS_VS_END            3145728ULL
"""

LAPIS_VS_WRITE = """\tif (lapis_vs_on) {\t/* lapis: the store area of iosroot, through this kernel's own driver (apply.py 22) */
\t\textern int ufshc_write_log(uint32_t lba, const uint8_t *src, uint32_t blocks);
\t\tint lapis_e = 0;

\t\tif (nbs != 4096 || offset / nbs < LAPIS_VS_FIRST || (offset + len) / nbs > LAPIS_VS_END) {
\t\t\tufs_write_refused++;
\t\t\treturn EROFS;
\t\t}
\t\twhile (len > 0 && lapis_e == 0) {
\t\t\tuint32_t n = len / nbs > 64 ? 64 : (uint32_t)(len / nbs);

\t\t\tlapis_e = ufshc_write_log((uint32_t)(LAPIS_VS_PART_FIRST + offset / nbs), src, n);
\t\t\tif (lapis_e == 0) {
\t\t\t\tufs_writes++;
\t\t\t\tufs_write_bytes += (uint64_t)n * nbs;
\t\t\t} else {
\t\t\t\tufs_write_errors++;
\t\t\t\tprintf("var_store: lapis: a write at block %llu failed: %d\\n", offset / nbs, lapis_e);
\t\t\t}
\t\t\toffset += (uint64_t)n * nbs;
\t\t\tsrc += (uint64_t)n * nbs;
\t\t\tlen -= (uint64_t)n * nbs;
\t\t}
\t\treturn lapis_e;
\t}
"""

LAPIS_VS_PART = """\t{\t/* lapis: iosroot again as "darwin", hakios's store partition (apply.py 22, ufs_write=1) */
\t\tuint32_t lapis_w = 0;
\t\tif (PE_parse_boot_argn("ufs_write", &lapis_w, sizeof(lapis_w)) && lapis_w == 1) {
\t\t\tstrlcpy((char *)b->part[2].name, "darwin", sizeof(b->part[2].name));
\t\t\tb->part[2].block_size = 4096;
\t\t\tb->part[2].blocks = LAPIS_VS_END;
\t\t\tb->part[2].start_lba = LAPIS_VS_PART_FIRST;
\t\t\tb->part[2].unit = LAPIS_UFS_LUN;
\t\t\tb->part[2].lun = LAPIS_UFS_LUN;
\t\t\tb->parts = 3;
\t\t}
\t}
"""

LAPIS_VS_NATIVE = """\t\t\t\tif (ufs_parts > 2 && strcmp((const char *)ufs_page->part[2].name, "darwin") == 0) {
\t\t\t\t\t/* lapis: /dev/rufs_darwin, read here too, and the one device that takes writes (apply.py 22) */
\t\t\t\t\tufs_lun[2] = LAPIS_UFS_LUN;
\t\t\t\t\tufs_lun_offset[2] = LAPIS_VS_PART_FIRST * 4096;
\t\t\t\t\tufs_write_part = 2;
\t\t\t\t\tlapis_vs_on = true;
\t\t\t\t\tprintf("lapis ufs: /dev/rufs_darwin is iosroot; it takes writes in blocks %llu..%llu alone (var_store)\\n",
\t\t\t\t\t    LAPIS_VS_FIRST, LAPIS_VS_END);
\t\t\t\t}
"""

LAPIS_VS_WHITELIST = """/* lapis: and WRITE(10) to LUN 2 inside iosroot's var_store area (apply.py 22) */
static bool
lapis_store_write_ok(const uint8_t *upiu, uint32_t dw0)
{
	const uint8_t *cdb = upiu + 16;
	uint64_t lba = (uint64_t)cdb[2] << 24 | (uint64_t)cdb[3] << 16 | (uint64_t)cdb[4] << 8 | cdb[5];
	uint64_t blocks = (uint64_t)cdb[7] << 8 | cdb[8];
	uint64_t expected = (uint64_t)upiu[12] << 24 | (uint64_t)upiu[13] << 16 | (uint64_t)upiu[14] << 8 | upiu[15];
	const uint64_t first = 290095040ULL / 8 + 6291456ULL + 2091520ULL, end = 290095040ULL / 8 + 6291456ULL + 3145728ULL;

	return (dw0 & UTRD_DD_MASK) == UTRD_DD_OUT && (dw0 & UTRD_CT_MASK) == UTRD_CT_UFS &&
	       (upiu[0] & 0x3f) == UPIU_COMMAND && upiu[1] == UPIU_FLAG_WRITE && upiu[2] == LAPIS_LOG_LUN &&
	       (upiu[4] & 0x0f) == 0 && cdb[0] == 0x2a && blocks != 0 && expected == blocks * BLOCK &&
	       lba >= first && lba + blocks <= end;
}

"""


def lapis_var_store(root):
    edit(root, 'bsd/dev/board/ufs.c', 'static int\nufs_write(uint32_t part, uint64_t offset, const uint8_t *src, uint64_t len)\n',
         LAPIS_VS_DEFS + 'static bool lapis_vs_on;\t/* lapis: var_store writes go to iosroot\'s store area (apply.py 22) */\n\n')
    edit(root, 'bsd/dev/board/ufs.c',
         '\tif (offset / nbs < UFS_WRITE_FIRST || offset > ufs_part_bytes(part) ||\n', LAPIS_VS_WRITE)
    edit(root, 'bsd/dev/board/ufs.c', '\tb->part[1].flags = BLOCK_PART_UNIT;\n', LAPIS_VS_PART, before=False)
    edit(root, 'bsd/dev/board/ufs.c', '\t\t\t\tufs_lun_offset[0] = LAPIS_IOSROOT_FIRST * 4096;\n', LAPIS_VS_NATIVE,
         before=False)
    edit(root, 'bsd/dev/board/ufshc.c', 'static const char *\nhc_refusal(', LAPIS_VS_WHITELIST)
    edit(root, 'bsd/dev/board/ufshc.c', '\tif (lapis_log_write_ok(upiu, dw0)) {',
         '\tif (lapis_store_write_ok(upiu, dw0)) {\t/* lapis: and the var_store area (apply.py 22) */\n'
         '\t\treturn NULL;\n'
         '\t}\n')


def lapis_modem_inventory(root):
    import shutil
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.dirname(os.path.dirname(here))
    board = os.path.join(root, 'bsd/dev/board')
    shutil.copyfile(os.path.join(here, 'lapis_touch', 'lapis_modem_inventory.c'),
                    os.path.join(board, 'lapis_modem_inventory.c'))
    with open(os.path.join(repo, 'device/lapis_modem_map.json'), encoding='utf-8') as f:
        modem = json.load(f)
    ccif, dpmaif = modem['ccif'], modem['dpmaif']
    md_control, smem = modem['md_control'], modem['shared_memory']
    number = lambda value: int(value, 0)
    macros = {
        'LAPIS_CCIF_AP': number(ccif['ap_base']),
        'LAPIS_CCIF_MD': number(ccif['md_base']),
        'LAPIS_CCIF_SIZE': number(ccif['size']),
        'LAPIS_DPMAIF': number(dpmaif['base']),
        'LAPIS_DPMAIF_SIZE': number(dpmaif['size']),
        'LAPIS_MD_CONTROL': number(md_control['base']),
        'LAPIS_MD_CONTROL_SIZE': number(md_control['size']),
        'LAPIS_MD_C_SMEM': number(smem['cache_base']),
        'LAPIS_MD_C_SMEM_SIZE': number(smem['cache_size']),
        'LAPIS_MD_NC_SMEM': number(smem['nocache_base']),
        'LAPIS_MD_NC_SMEM_SIZE': number(smem['nocache_size']),
        'LAPIS_DPMAIF_CACHE_SIZE': number(dpmaif['cache_size']),
        'LAPIS_DPMAIF_NOCACHE_SIZE': number(dpmaif['nocache_size']),
        'LAPIS_DPMAIF_POOL_ALLOC_BASE': number(dpmaif['pool_alloc_base']),
        'LAPIS_DPMAIF_POOL_ALLOC_SIZE': number(dpmaif['pool_alloc_size']),
    }
    lines = ['/* lapis: generated from device/lapis_modem_map.json (apply.py 23) */']
    lines.extend(f'#define {name} 0x{value:x}ULL' for name, value in macros.items())
    lines.append(f'#define LAPIS_CCIF_IRQ_AP {ccif["irqs"][0]}u')
    lines.append(f'#define LAPIS_CCIF_IRQ_MD {ccif["irqs"][1]}u')
    lines.append(f'#define LAPIS_DPMAIF_IRQ_RX {dpmaif["irqs"][0]}u')
    lines.append(f'#define LAPIS_DPMAIF_IRQ_TX {dpmaif["irqs"][1]}u')
    lines.append(f'#define LAPIS_MD_CONTROL_IRQ {md_control["irq"]}u')
    header = os.path.join(board, 'lapis_modem_map.h')
    with open(header, 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines) + '\n')
    edit(root, 'bsd/conf/files', 'bsd/dev/board/lapis_wifi.c\tstandard\n',
         '# lapis: inventory-only modem resource map (apply.py 23)\n'
         'bsd/dev/board/lapis_modem_inventory.c\tstandard\n', before=False)
    edit(root, 'bsd/dev/board/drivers.c',
         '\thakios_net_init();             /* en0, if something carries its frames */\n',
         '\t{\t/* lapis: print modem resource map only on explicit request (apply.py 23) */\n'
         '\t\textern void hakios_lapis_modem_inventory_init(void);\n'
         '\t\thakios_lapis_modem_inventory_init();\n'
         '\t}\n', before=False)
    # k212: ATF's answers on the modem LK left (MD_CHECK_DONE/FLAG/BOOT_STATUS only), boot-arg lapismodem_state=1
    shutil.copyfile(os.path.join(here, 'lapis_touch', 'lapis_modem_state.c'),
                    os.path.join(board, 'lapis_modem_state.c'))
    # k285: en1 over DPMAIF (hakios cell.c on lapis_dp_*), #included by lapis_modem_state.c
    shutil.copyfile(os.path.join(here, 'lapis_touch', 'lapis_cell.c'),
                    os.path.join(board, 'lapis_cell.c'))
    edit(root, 'bsd/conf/files', 'bsd/dev/board/lapis_modem_inventory.c\tstandard\n',
         'bsd/dev/board/lapis_modem_state.c\tstandard\n', before=False)
    edit(root, 'bsd/dev/board/drivers.c', '\t\thakios_lapis_modem_inventory_init();\n',
         '\t\textern void hakios_lapis_modem_state_init(void);\t/* k212: lapismodem_state=1 */\n'
         '\t\thakios_lapis_modem_state_init();\n', before=False)


def lapis_wifi(root):
    import shutil
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.dirname(os.path.dirname(here))
    board = os.path.join(root, 'bsd/dev/board')
    for name in ('lapis_wifi.c', 'lapis_wifi_bringup.c', 'lapis_wifi_crypto.h'):
        shutil.copyfile(os.path.join(here, 'lapis_touch', name), os.path.join(board, name))
    for name in LAPIS_WIFI_SHARED:
        shutil.copyfile(os.path.join(repo, 'device/experiments/wifi-adie-sleep-top-2026-12-06', name),
                        os.path.join(board, name))
    private = os.path.join(here, 'lapis_wifi_private')
    have = all(os.path.isfile(os.path.join(private, n)) for n in LAPIS_WIFI_PRIVATE)
    if have:
        for name in LAPIS_WIFI_PRIVATE:
            shutil.copyfile(os.path.join(private, name), os.path.join(board, name))
    with open(os.path.join(board, 'lapis_wifi_data.h'), 'w') as out:
        out.write('/* lapis: written by device/xnu27-patches/apply.py 20 */\n')
        out.write(f'#define LAPIS_WIFI_HAVE_DATA {1 if have else 0}\n')
    print(f'apply.py: bsd/dev/board: the Wi-Fi driver copied, {"with" if have else "WITHOUT"} the device\'s data')
    edit(root, 'bsd/conf/files', 'bsd/dev/board/goodix.c\tstandard\n',
         '# lapis: the Wi-Fi (apply.py 20)\n'
         'bsd/dev/board/lapis_wifi.c\tstandard\n', before=False)
    edit(root, 'bsd/dev/board/drivers.c', '\thakios_net_init();             /* en0, if something carries its frames */\n',
         '\t{\t/* lapis: the Wi-Fi, boot-arg lapiswifi=1 (apply.py 20) */\n'
         '\t\textern void hakios_lapis_wifi_init(void);\n'
         '\t\thakios_lapis_wifi_init();\n'
         '\t}\n', before=False)
    # wifid asked for the last deauthentication (DEAUTH, 29) after a scan on k64, was refused, and no join (ASSOCIATE) followed
    edit(root, 'bsd/dev/board/apple80211.c', '\tcase 106: {\n',
         '\tcase 29: {                              /* lapis: the last deauthentication: none (apply.py 20) */\n'
         '\t\tstruct {\n'
         '\t\t\tuint32_t version, reason;\n'
         '\t\t\tuint8_t address[6], unused[2];\n'
         '\t\t} answer = { .version = 1 };\n'
         '\n'
         '\t\treturn give(request, &answer, sizeof(answer));\n'
         '\t}\n')
    # Darwin 27's ASSOCIATE is 656 bytes, not 16.5's 592, and its fields moved (k65: "authentication 0x1", "a key of 1 byte
    # of kind 32"). Its layout to the log, not its contents: a word's value only when it is under 0x10000 and has no
    # printable byte; the name, the passphrase and any key show as ########.
    edit(root, 'bsd/dev/board/apple80211.c',
         '\tif (request->req_len < offsetof(struct apple80211_assoc, rest)) {\n\t\treturn EINVAL;\n\t}\n',
         '\t{\t/* lapis: the request\'s layout, not its contents (apply.py 20) */\n'
         '\t\tsize_t n = MIN((size_t)request->req_len, (size_t)1024);\n'
         '\t\tuint8_t *raw = kalloc_data(n, Z_WAITOK | Z_ZERO);\n'
         '\n'
         '\t\tif (raw != NULL && copyin(request->req_data, raw, n) == 0) {\n'
         '\t\t\tfor (size_t at = 0; at < n; at += 32) {\n'
         '\t\t\t\tchar line[200];\n'
         '\t\t\t\tsize_t used = (size_t)snprintf(line, sizeof(line), "apple80211: join request +%03zx:", at);\n'
         '\t\t\t\tbool zero = true;\n'
         '\n'
         '\t\t\t\tfor (size_t w = at; w < at + 32 && w < n; w += 4) {\n'
         '\t\t\t\t\tuint32_t v = 0;\n'
         '\t\t\t\t\tbool printable = false;\n'
         '\n'
         '\t\t\t\t\tfor (size_t k = 0; k < 4 && w + k < n; k++) {\n'
         '\t\t\t\t\t\tv |= (uint32_t)raw[w + k] << (8 * k);\n'
         '\t\t\t\t\t\tprintable |= raw[w + k] >= 0x20 && raw[w + k] <= 0x7e;\n'
         '\t\t\t\t\t}\n'
         '\t\t\t\t\tzero &= v == 0;\n'
         '\t\t\t\t\tif (v < 0x10000 && !printable) {\n'
         '\t\t\t\t\t\tused += (size_t)snprintf(line + used, sizeof(line) - used, " %08x", v);\n'
         '\t\t\t\t\t} else {\n'
         '\t\t\t\t\t\tused += (size_t)snprintf(line + used, sizeof(line) - used, " ########");\n'
         '\t\t\t\t\t}\n'
         '\t\t\t\t}\n'
         '\t\t\t\tif (!zero) {\n'
         '\t\t\t\t\thakios_say("%s\\n", line);\n'
         '\t\t\t\t}\n'
         '\t\t\t}\n'
         '\t\t}\n'
         '\t\tif (raw != NULL) {\n'
         '\t\t\tmemset_s(raw, n, 0, n);\n'
         '\t\t\tkfree_data(raw, n);\n'
         '\t\t}\n'
         '\t}\n', before=False)
    # k66 found Darwin 27's ASSOCIATE (656 bytes): 16.5's with mode, auth_lower and auth_upper as 32-bit words, so all
    # after them is 4 bytes later (ssid_length 0x10, the name 0x14, the access point 0x34, the key's kind 0x44, the key
    # 0x4c). wifid gives the key itself (kind 6, 32 bytes), made from the passphrase. Read into 16.5's struct here.
    edit(root, 'bsd/dev/board/apple80211.c',
         '\t/* (lengths and kinds only: the name, the access point and the key stay out of the log) */\n',
         '\tif (request->req_len >= 656) {\t/* lapis: Darwin 27\'s layout (apply.py 20) */\n'
         '\t\tuint8_t *raw = kalloc_data(0x8c, Z_WAITOK | Z_ZERO);\n'
         '\t\tuint32_t word[3];\n'
         '\n'
         '\t\tif (raw == NULL || (error = copyin(request->req_data, raw, 0x8c)) != 0) {\n'
         '\t\t\terror = raw == NULL ? ENOMEM : error;\n'
         '\t\t} else {\n'
         '\t\t\tmemcpy(word, raw + 4, sizeof(word));\n'
         '\t\t\tasked->mode = (uint16_t)word[0];\n'
         '\t\t\tasked->auth_lower = (uint16_t)word[1];\n'
         '\t\t\tasked->auth_upper = (uint16_t)word[2];\n'
         '\t\t\t/* (through a byte pointer: XNU\'s memcpy checks the member it is given, and a 124-byte copy to\n'
         '\t\t\t * &asked->ssid_length, 4 bytes, was its fatal trap: k67 and k68 panicked here) */\n'
         '\t\t\tmemcpy((uint8_t *)asked + offsetof(struct apple80211_assoc, ssid_length), raw + 0x10,\n'
         '\t\t\t    offsetof(struct apple80211_assoc, rest) - offsetof(struct apple80211_assoc, ssid_length));\n'
         '\t\t}\n'
         '\t\tif (raw != NULL) {\n'
         '\t\t\tmemset_s(raw, 0x8c, 0, 0x8c);\n'
         '\t\t\tkfree_data(raw, 0x8c);\n'
         '\t\t}\n'
         '\t\tif (error != 0) {\n'
         '\t\t\tgoto out;\n'
         '\t\t}\n'
         '\t}\n')

    # k67 panicked within 2 s of the join, before the sweetlog writer's next flush: nothing of it reached the log. The
    # writer can be hurried now (lapis_log_flush_now(): one flush, waited for up to 1 s), and the join flushes at each step.
    edit(root, 'bsd/dev/board/ufs.c', 'static void\nlapis_log_writer(__unused void *arg, __unused wait_result_t wr)\n',
         '/* lapis: the writer hurried (apply.py 20): what it has written so far, and a flush asked for now */\n'
         'static volatile uint64_t lapis_log_flushed;\n'
         'static volatile int lapis_log_hurry, lapis_log_running;\n'
         '\n'
         'void lapis_log_flush_now(void);\n'
         'void\n'
         'lapis_log_flush_now(void)\n'
         '{\n'
         '\tuint64_t want = lapis_log_total;\n'
         '\n'
         '\tif (!lapis_log_running) {\n'
         '\t\treturn;\n'
         '\t}\n'
         '\tlapis_log_hurry = 1;\n'
         '\tfor (unsigned i = 0; i < 100 && lapis_log_flushed < want; i++) {\n'
         '\t\tIOSleep(10);\n'
         '\t}\n'
         '}\n'
         '\n')
    edit(root, 'bsd/dev/board/ufs.c', '\t\tIOSleep(2000);\n\t}\n}\n\nstatic bool\nlapis_ufs_requested(void)\n',
         '\t\tlapis_log_flushed = done;\t/* lapis: 2 s, or less when hurried (apply.py 20) */\n'
         '\t\tlapis_log_running = 1;\n'
         '\t\tif (lapis_log_running) {\n'
         '\t\t\tfor (unsigned i = 0; i < 200 && !lapis_log_hurry; i++) {\n'
         '\t\t\t\tIOSleep(10);\n'
         '\t\t\t}\n'
         '\t\t\tlapis_log_hurry = 0;\n'
         '\t\t\tcontinue;\n'
         '\t\t}\n')
    edit(root, 'bsd/dev/board/apple80211.c', '\tswitch (event) {\n\tcase HAKIOS_STA_POWER:\n',
         '\tif (event == HAKIOS_STA_JOIN_DONE || event == HAKIOS_STA_LINK) {\t/* lapis: to the log now (apply.py 20) */\n'
         '\t\textern void lapis_log_flush_now(void);\n'
         '\t\tlapis_log_flush_now();\n'
         '\t}\n')
    edit(root, 'bsd/dev/board/apple80211.c', '\terror = hakios_sta_ask_join(what);\n',
         '\t{\t/* lapis: the join handed on, to the log now (apply.py 20) */\n'
         '\t\textern void lapis_log_flush_now(void);\n'
         '\t\thakios_say("apple80211: the join goes to the station (%u bytes of name, security %u)\\n", what->ssid_length,\n'
         '\t\t    (unsigned)what->security);\n'
         '\t\tlapis_log_flush_now();\n'
         '\t}\n')

    # The slow tap on a network (k69): between Settings opening and the join the kernel only saw wifid's COUNTRY_CODE
    # sets, refused, and requests of numbers not known. The country code is answered now (kept as wifid sets it), and
    # each request line has the time in ms, to see where the seconds go.
    edit(root, 'bsd/dev/board/apple80211.c', '\tcase 43:\n\tcase 44: {',
         '\tcase 51: {\t/* lapis: the country code wifid set, as it set it (apply.py 20) */\n'
         '\t\textern char lapis_country[3];\n'
         '\t\tstruct {\n'
         '\t\t\tuint32_t version;\n'
         '\t\t\tchar code[4];\n'
         '\t\t} answer = { .version = 1 };\n'
         '\n'
         '\t\tif (lapis_country[0] == 0) {\n'
         '\t\t\treturn ENXIO;\n'
         '\t\t}\n'
         '\t\tmemcpy(answer.code, lapis_country, 3);\n'
         '\t\treturn request->req_len < sizeof(answer) ? give(request, lapis_country, 3) : give(request, &answer, sizeof(answer));\n'
         '\t}\n')
    edit(root, 'bsd/dev/board/apple80211.c', '\tcase 10:\n\t\treturn set_scan(request, said, said_size);\n',
         '\tcase 51: {\t/* lapis: the country code, kept for the get (apply.py 20) */\n'
         '\t\textern char lapis_country[3];\n'
         '\t\tuint8_t asked[8];\n'
         '\t\tint error;\n'
         '\n'
         '\t\tif (request->req_len < sizeof(asked) || (error = copyin(request->req_data, asked, sizeof(asked))) != 0) {\n'
         '\t\t\treturn request->req_len < sizeof(asked) ? EINVAL : error;\n'
         '\t\t}\n'
         '\t\tmemcpy(lapis_country, asked + 4, 3);\n'
         '\t\tsnprintf(said, said_size, " (a country code; which, not logged)");\n'
         '\t\treturn 0;\n'
         '\t}\n')
    edit(root, 'bsd/dev/board/apple80211.c', '/* An Apple80211 request for the radio\'s interface, from the process that is running now. */\n',
         'char lapis_country[3];\t\t/* lapis: as wifid set it (apply.py 20) */\n\n')
    edit(root, 'bsd/dev/board/apple80211.c', '\tif (said < 800) {\n\t\tsaid++;\n',
         '\t\t{\t/* lapis: the time, to see where a slow join goes (apply.py 20) */\n'
         '\t\t\tuint64_t ns;\n'
         '\n'
         '\t\t\tabsolutetime_to_nanoseconds(mach_absolute_time(), &ns);\n'
         '\t\t\tprintf("[%llu.%03llu] ", ns / 1000000000ULL, (ns / 1000000ULL) % 1000ULL);\n'
         '\t\t}\n', before=False)

    # k70: joined and frames passing, but Settings said the join failed. Darwin 27's IO80211 (__eventRead) takes a join's
    # outcome from ASSOC_DONE's data when it is 4 bytes, and otherwise uses 0, which __errorForAssociateResult turns into
    # -3902 (its table: 1 -> 0, 9 -> -3905 timeout, 2.. -> -3906..). hakios posted the event with no data.
    edit(root, 'bsd/dev/board/apple80211.c', '\t\tpost(EVENT_ASSOC_DONE, NULL, 0);\n',
         '\t\tif (join_result != 0) {\t/* lapis: the join\'s outcome event, as Darwin 27 reads it (apply.py 20) */\n'
         '\t\t\tstatic uint8_t outcome[540];\t/* 10 x 52-byte entries, then +520, +528, +532 result, +536 failed */\n'
         '\t\t\tuint32_t failed = join_result != 1, result = join_result;\n'
         '\n'
         '\t\t\tbzero(outcome, sizeof(outcome));\n'
         '\t\t\tmemcpy(outcome + 532, &result, sizeof(result));\n'
         '\t\t\tmemcpy(outcome + 536, &failed, sizeof(failed));\n'
         '\t\t\tpost(EVENT_ASSOC_DONE, outcome, sizeof(outcome));\n'
         '\t\t\tbreak;\n'
         '\t\t}\n')

    # k71: still "couldn't join". When the join is wifid's asynchronous one, __eventRead hands ASSOC_DONE's data to
    # __dispatchAsyncAssocEvent whatever its length, and that reads a 540-byte struct: 10 52-byte entries (a MAC and
    # u32s), u32s at +520 and +528 (a 1000.. reason), the result at +532 and, at +536, nonzero for a failed join. With
    # +536 zero it asks request 21 for the result (1: joined). A 4-byte event left +536 as wifid's 0xaa stack fill. The
    # event is bigger than one mbuf (MLEN), so kernel events up to a cluster go in one.
    edit(root, 'bsd/kern/kern_event.c', '\tif (total_size > MLEN) {\n\t\tos_atomic_inc(&kevtstat.kes_toobig, relaxed);\n',
         '\tbool lapis_big = total_size > MLEN && total_size <= MCLBYTES;\t/* lapis: up to a cluster (apply.py 20) */\n'
         '\tif (lapis_big) {\n'
         '\t\ttotal_size = MLEN;\t/* (counted again below) */\n'
         '\t}\n')
    edit(root, 'bsd/kern/kern_event.c', '\tm = m_get(wait, MT_DATA);\n',
         '\tif (lapis_big && m != NULL) {\t/* lapis: the event, in a cluster (apply.py 20) */\n'
         '\t\tm_free(m);\n'
         '\t\tm = m_getcl(wait, MT_DATA, 0);\n'
         '\t}\n', before=False)


IMU_HUB_SEAM = r"""/*
 * lapis: a sensor hub's samples (lapis_keys.c: the SCP's BMI260, lapisscp=4). Android's units and axes: acceleration in
 * mm/s^2 (+9807 on z flat face up), rates in micro-rad/s, x right, y up the screen, z out of it -- Darwin's axes, with
 * gravity's sign the other way (an iPhone flat face up reads z -1 g): the mount turns no axis and flips all three, the
 * gyroscope's (sensor_gyro_mount) flips none. Then the same hw.sensors.* as a chip of the board's own.
 */
void
lapis_imu_hub_start(void)
{
	accel.mount = (struct sensor_mount){ { 0, 1, 2 }, { -1, -1, -1 } };
	accel.scale = (struct sensor_scale){ 1000, 9807 };
	sensors_accel_reset(&accel);
	PE_parse_boot_argn("orientation_hid", &give_darwin, sizeof(give_darwin));
	PE_parse_boot_argn("motion_hid", &give_motion, sizeof(give_motion));
	PE_parse_boot_argn("gyro_hid", &give_gyro, sizeof(give_gyro));
	if (!sensor_gyro_mount(&accel.mount, &gyro_mount)) {
		give_gyro = 0;
	}
	gyro_scale = (struct sensor_scale){ 1, 1000 };
	say("imu: the SCP's accelerometer%s: the orientation followed; %s\n", give_gyro ? " and gyroscope" : "",
	    give_darwin ? (give_motion ? "Darwin is given it and the samples (hw.sensors.hid, hw.sensors.motion 1)" :
	    "Darwin is given it (hw.sensors.hid 1)") : "Darwin is not given it (orientation_hid=0)");
	__atomic_store_n(&motion_for_darwin, give_darwin && give_motion ? 1 : 0, __ATOMIC_SEQ_CST);
	__atomic_store_n(&followed_for_darwin, give_darwin ? 1 : 0, __ATOMIC_SEQ_CST);
}

/* one accelerometer sample (mm/s^2), with the gyroscope's latest rates (micro-rad/s) when GYRO is not NULL */
void
lapis_imu_hub_sample(const int32_t a[3], const int32_t *gyro)
{
	struct sensor_sample mg, rate = { { 0, 0, 0 } };
	bool rated = gyro != NULL && give_gyro && __atomic_load_n(&motion_for_darwin, __ATOMIC_SEQ_CST);
	int now;

	mg = sensor_to_darwin(&accel.mount, &accel.scale, (struct sensor_sample){ { a[0], a[1], a[2] } });
	if (rated) {
		rate = sensor_to_darwin(&gyro_mount, &gyro_scale, (struct sensor_sample){ { gyro[0], gyro[1], gyro[2] } });
	}
	now = sensors_accel_raw(&accel, a[0], a[1], a[2]);
	if (now != shown_orientation) {
		changes++;
		say("imu: %s (%d %d %d milli-g)\n", orientation_names[now], mg.v[0], mg.v[1], mg.v[2]);
	}
	lck_spin_lock(&shown_lock);
	for (unsigned i = 0; i < 3; i++) {
		shown_mg[i] = mg.v[i];
		shown_rate[i] = rate.v[i];
	}
	shown_rate_ok = rated;
	shown_orientation = now;
	shown_time = mach_absolute_time();
	shown_number = ++samples;
	lck_spin_unlock(&shown_lock);
	if (rated && !__atomic_load_n(&gyro_for_darwin, __ATOMIC_SEQ_CST)) {
		say("imu: the SCP's gyroscope answers (%d %d %d milli-rad/s): its rates are given to Darwin's motion stack "
		    "(hw.sensors.gyro 1)\n", rate.v[0], rate.v[1], rate.v[2]);
		__atomic_store_n(&gyro_for_darwin, 1, __ATOMIC_SEQ_CST);
	}
}

/*
 * k150: the hub's magnetometer (the SCP's qmc6308, gain 1000: Android's micro-tesla x 1000 = nano-tesla). Android's
 * axes for a magnetic field are Darwin's (only gravity's sign differs, and a field has none): taken as they come.
 * hw.sensors.mag "NUMBER TIME X Y Z ACCURACY" (nT, TIME mach_absolute_time, ACCURACY the hub's 0..3) for backboardd's
 * library's compass service; hw.sensors.compass 1 from the first sample.
 */
static volatile int32_t compass_for_darwin;
static int32_t shown_nt[3], shown_mag_accuracy;
static uint32_t shown_mag_number;
static uint64_t shown_mag_time;

void
lapis_imu_hub_mag(const int32_t m[3], int accuracy)
{
	lck_spin_lock(&shown_lock);
	for (unsigned i = 0; i < 3; i++) {
		shown_nt[i] = m[i];
	}
	shown_mag_accuracy = accuracy;
	shown_mag_time = mach_absolute_time();
	shown_mag_number++;
	lck_spin_unlock(&shown_lock);
	if (!__atomic_load_n(&compass_for_darwin, __ATOMIC_SEQ_CST)) {
		say("imu: the SCP's magnetometer answers (%d %d %d nT, accuracy %d): given to Darwin (hw.sensors.compass 1)\n",
		    m[0], m[1], m[2], accuracy);
		__atomic_store_n(&compass_for_darwin, 1, __ATOMIC_SEQ_CST);
	}
}

static int
sysctl_mag SYSCTL_HANDLER_ARGS
{
#pragma unused(oidp, arg1, arg2)
	char text[128];
	int32_t nt[3], accuracy;
	uint32_t number;
	uint64_t time;

	lck_spin_lock(&shown_lock);
	number = shown_mag_number;
	time = shown_mag_time;
	accuracy = shown_mag_accuracy;
	for (unsigned i = 0; i < 3; i++) {
		nt[i] = shown_nt[i];
	}
	lck_spin_unlock(&shown_lock);
	snprintf(text, sizeof(text), "%u %llu %d %d %d %d", number, (unsigned long long)time, nt[0], nt[1], nt[2], accuracy);
	return SYSCTL_OUT(req, text, strlen(text) + 1);
}

SYSCTL_PROC(_hw_sensors, OID_AUTO, mag, CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_LOCKED, NULL, 0, sysctl_mag, "A",
    "the latest magnetometer sample: its number, mach_absolute_time, x y z in nano-tesla on Darwin's axes, accuracy 0..3");
SYSCTL_INT(_hw_sensors, OID_AUTO, compass, CTLFLAG_RD | CTLFLAG_LOCKED, __DEVOLATILE(int32_t *, &compass_for_darwin), 0,
    "1 once the magnetometer's samples are in hw.sensors.mag");

"""


def lapis_touch(root):
    import hashlib
    import shutil
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.dirname(os.path.dirname(here))
    board = os.path.join(root, 'bsd/dev/board')
    for name in ('nt38771_report_parser.c', 'nt38771_report_parser.h', 'nt38771_touch_state.c',
                 'nt38771_touch_state.h', 'nt38771_pipeline.c', 'nt38771_pipeline.h'):
        shutil.copyfile(os.path.join(repo, 'device', name), os.path.join(board, name))
    shutil.copyfile(os.path.join(here, 'lapis_touch/lapis_touch.c'), os.path.join(board, 'lapis_touch.c'))
    shutil.copyfile(os.path.join(here, 'lapis_touch/lapis_keys.c'), os.path.join(board, 'lapis_keys.c'))
    shutil.copyfile(os.path.join(here, 'lapis_touch/lapis_battery.c'), os.path.join(board, 'lapis_battery.c'))
    shutil.copyfile(os.path.join(here, 'lapis_touch/lapis_sound.c'), os.path.join(board, 'lapis_sound.c'))
    shutil.copyfile(os.path.join(here, 'lapis_touch/lapis_cpufreq.c'), os.path.join(board, 'lapis_cpufreq.c'))
    shutil.copyfile(os.path.join(here, 'lapis_touch/lapis_haptic.c'), os.path.join(board, 'lapis_haptic.c'))
    shutil.copyfile(os.path.join(here, 'lapis_touch/lapis_camera.c'), os.path.join(board, 'lapis_camera.c'))
    # k172: MediaTek's SENINF set-up for the main camera, recorded (lapis_touch/lapis_seninf_seq.h)
    shutil.copyfile(os.path.join(here, 'lapis_touch/lapis_seninf_seq.h'), os.path.join(board, 'lapis_seninf_seq.h'))
    # k171: Android's writes to the S5KHPE (not in the repository: Samsung's patch is in them) as lapis_s5khpe_seq.h
    seq_path = os.path.join(repo, 'device/captures/lapis_s5khpe_stream_seq_2026-12-08.bin')
    seq = open(seq_path, 'rb').read() if os.path.exists(seq_path) else b''
    with open(os.path.join(board, 'lapis_s5khpe_seq.h'), 'w') as out:
        out.write("/* lapis k171: generated from device/captures/lapis_s5khpe_stream_seq_2026-12-08.bin (Android's writes "
                  "to the S5KHPE, i2c trace + imgsensor.ko tables) */\n")
        out.write('static const unsigned char lapis_s5khpe_seq[] = {\n')
        for off in range(0, len(seq), 16):
            out.write('\t' + ', '.join(f'0x{x:02x}' for x in seq[off:off + 16]) + ',\n')
        out.write('%s};\n' % ('' if seq else '\t0,\n'))
    shutil.copyfile(os.path.join(here, 'lapis_touch/lapis_gpu.c'), os.path.join(board, 'lapis_gpu.c'))
    shutil.copyfile(os.path.join(here, 'lapis_touch/LapisGPU.cpp'), os.path.join(root, 'iokit/Kernel/LapisGPU.cpp'))
    edit(root, 'iokit/conf/files', 'iokit/Kernel/BoardBattery.cpp\t\t\toptional iokitcpp\n',
         '# lapis: the Mali for programs (apply.py 15)\n'
         'iokit/Kernel/LapisGPU.cpp\t\t\toptional iokitcpp\n', before=False)
    # 16: the motion sensor through the SCP (lapis_touch/lapis_keys.c, lapisscp=4): imu.c's hw.sensors.* fed by a hub
    edit(root, 'bsd/dev/board/imu.c', 'void\nhakios_imu_init(void)\n', IMU_HUB_SEAM)
    fw = open(os.path.join(repo, 'device/novatek_ts_fw_tm_hyperos4.bin'), 'rb').read()
    if hashlib.sha256(fw).hexdigest() != NVT_FW_SHA256 or len(fw) != 196608 or fw[0x2f000] + fw[0x2f001] != 0xff:
        sys.exit('apply.py: the NT38771 firmware is not the one expected')
    with open(os.path.join(board, 'lapis_nt38771_fw_data.h'), 'w') as out:
        out.write('/* lapis: generated by device/xnu27-patches/apply.py from device/novatek_ts_fw_tm_hyperos4.bin */\n')
        out.write('static const unsigned char lapis_nt38771_fw[] = {\n')
        for off in range(0, len(fw), 16):
            out.write('\t' + ', '.join(f'0x{x:02x}' for x in fw[off:off + 16]) + ',\n')
        out.write('};\n')
    print('apply.py: bsd/dev/board: the NT38771 driver, its parser and firmware copied')
    edit(root, 'bsd/conf/files', 'bsd/dev/board/goodix.c\tstandard\n',
         '# lapis: the NT38771 touch screen (apply.py 8)\n'
         'bsd/dev/board/lapis_touch.c\tstandard\n'
         'bsd/dev/board/lapis_keys.c\tstandard\n'
         'bsd/dev/board/lapis_battery.c\tstandard\n'
         'bsd/dev/board/lapis_sound.c\tstandard\n'
         'bsd/dev/board/lapis_cpufreq.c\tstandard\n'
         'bsd/dev/board/lapis_haptic.c\tstandard\n'
         'bsd/dev/board/lapis_camera.c\tstandard\n'
         'bsd/dev/board/lapis_gpu.c\tstandard\n'
         'bsd/dev/board/nt38771_report_parser.c\tstandard\n'
         'bsd/dev/board/nt38771_touch_state.c\tstandard\n'
         'bsd/dev/board/nt38771_pipeline.c\tstandard\n', before=False)
    edit(root, 'bsd/dev/board/drivers.c',
         'touch_controller_init(void)\n{\n\tint32_t asked = 0;\n',
         '\t{\t/* lapis: the NT38771 on SPI3, with boot-arg lapisnt=1 (apply.py 8) */\n'
         '\t\textern void hakios_lapis_touch_init(void);\n'
         '\t\tint32_t lapis_nt = 0;\n'
         '\t\tif (PE_parse_boot_argn("lapisnt", &lapis_nt, sizeof(lapis_nt)) && lapis_nt != 0) {\n'
         '\t\t\thakios_lapis_touch_init();\n'
         '\t\t\treturn;\n'
         '\t\t}\n'
         '\t}\n', before=False)

    # 12: the speakers (lapis_touch/lapis_sound.c): a sink of /dev/hakios-audio feeding the AFE -> I2S OUT4 -> the two
    # TFA9865 amps, as on iOS 16; boot-arg lapissound=1, after hakios_audio_init() made the device
    edit(root, 'bsd/dev/board/drivers.c', '\thakios_audio_init();           /* /dev/hakios-audio: what Darwin plays, to a sink */\n',
         '\t{\t/* lapis: the speakers (apply.py 12) */\n'
         '\t\textern void hakios_lapis_sound_init(void);\n'
         '\t\thakios_lapis_sound_init();\n'
         '\t\textern void hakios_lapis_haptic_init(void);\t/* apply.py 14: boot-arg lapishaptic=1 */\n'
         '\t\thakios_lapis_haptic_init();\n'
         '\t\textern void hakios_lapis_gpu_init(void);\t/* apply.py 15: the Mali, boot-arg lapisgpu=1 */\n'
         '\t\thakios_lapis_gpu_init();\n'
         '\t\textern void hakios_lapis_camera_init(void);\t/* k170: the main camera, boot-arg lapiscam=N */\n'
         '\t\thakios_lapis_camera_init();\n'
         '\t}\n', before=False)
    # 13: the CPU frequency (lapis_touch/lapis_cpufreq.c): the big cluster's DVFS domain enabled as Android's
    # mediatek-cpufreq-hw does, and a LUT index asked for; boot-arg lapisbig=1, first of the drivers
    edit(root, 'bsd/dev/board/drivers.c', '\thakios_board_init();',
         '\t{\t/* lapis: the big cores DVFS (apply.py 13) */\n'
         '\t\textern void hakios_lapis_cpufreq_init(void);\n'
         '\t\thakios_lapis_cpufreq_init();\n'
         '\t}\n', before=True)
    # 9: the buttons (lapis_touch/lapis_keys.c: Power and Vol+ from the MT6363 through PMIF, Vol- from GPIO 54),
    # into the same queue as HAKIOS_BUTTON_*, with boot-arg lapiskeys=1, before the Qualcomm ones
    edit(root, 'bsd/dev/board/drivers.c', '\tif (CONFIG_QCOM_BUTTONS) {\n',
         '\t{\t/* lapis: Power, Vol+ and Vol- (apply.py 9) */\n'
         '\t\textern void hakios_lapis_keys_init(void);\n'
         '\t\thakios_lapis_keys_init();\n'
         '\t\textern void hakios_lapis_battery_init(void);\t/* apply.py 10: boot-arg lapisbattery=1 */\n'
         '\t\thakios_lapis_battery_init();\n'
         '\t}\n')

    # 16: the display waits for LapisGPU (lapis_gpu.c lapis_gpu_surface_drawn): with metal=1 the render server draws
    # its frames on the Mali, and show() copied the surface before the GPU was done, through stale cache lines --
    # a black screen with every draw done (g4b)
    edit(root, 'iokit/Kernel/BoardGPU.cpp', 'bool\nMiniIOSurfaceDrawn(MiniIOSurface * surface, uint64_t milliseconds)\n',
         '/* lapis: lapis_gpu.c, for MiniIOSurfaceDrawn (apply.py 16) */\n'
         'extern "C" bool lapis_gpu_surface_drawn(void * pixels, uint64_t size, uint64_t milliseconds);\n\n')
    edit(root, 'iokit/Kernel/BoardGPU.cpp', '\tif (fence != 0 && gGPULock != NULL) {\n',
         '\t{\t/* lapis: the Mali\'s submissions, and the surface\'s cache lines (apply.py 16) */\n'
         '\t\tif (!lapis_gpu_surface_drawn(surface->kpixels, surface->info.allocSize, milliseconds)) {\n'
         '\t\t\treturn false;\n'
         '\t\t}\n'
         '\t}\n')

    # k72: Safari's pages never drew: com.apple.WebKit.GPU aborts in CA::CG::IOSurfaceDrawable::copy_cgimage on
    # "IOSurfaceGetAllocSize (_surface) >= data_size" (cg-iosurface-drawable.cpp:180), data_size = (h - 1) * the
    # surface's bytesPerRow + CoreAnimation's bytes a pixel for its format * w. Its table has 5 for RGB10A8 ('b3a8',
    # a colour plane and an alpha plane, what WebKit draws in for a wide-gamut screen) and 8 for the half-float
    # ones; the surfaces here are one plane of BGRA ('b3a8' made so above) and exactly rows x height. Two rows to
    # spare after the pixels: room for every format CoreAnimation counts up to three times what was made.
    edit(root, 'iokit/Kernel/MiniIOSurface.cpp', '\tif (wrapped == NULL) {\n\t\talloc = alignUp(alloc, (uint32_t) PAGE_SIZE);\n',
         '\tif (wrapped == NULL && (uint64_t) alloc < needed + 2 * (uint64_t) bpr &&\n'
         '\t    needed + 2 * (uint64_t) bpr <= MINISURF_MAX_ALLOC) {\t/* lapis: rows to spare, for CoreAnimation (apply.py 20) */\n'
         '\t\talloc = (uint32_t) (needed + 2 * (uint64_t) bpr);\n'
         '\t}\n')

    # k69-k71: backboardd aborted, and SpringBoard went with it, on "Assertion failed: (found != slist->end ()),
    # function push_surface, file ogl-context.cpp, line 1309" (also k30/k41: Sounds, swiping an app away). The window
    # server draws with CoreAnimation's software renderer (CA::OGL::SWContext): AsynchronousNode::retain_surface wraps
    # an IOSurface with the context's create_surface_from_iosurface and pushes it, and push_surface wants every surface
    # it is given in the context's list. GLES's and Metal's create_surface_from_iosurface call Context::track_surface;
    # SWContext's (0x1845b939c, through create_surface_from_data) does not. The kernel mends the shared cache's page:
    # where push_surface found the surface missing (0x18434f8c4: log, dump, assert) it now tracks it and goes on.
    uet = 'osfmk/arm64/user_exception_trace.c'
    edit(root, uet, '#include <vm/vm_shared_region_xnu.h>\n',
         '#include <vm/pmap.h>\t\t\t/* lapis: pmap_find_phys, phystokv (apply.py 20) */\n'
         '#include <arm/caches_internal.h>\n', before=False)
    edit(root, uet, 'void user_abort_trace(void);\n',
         '/*\n'
         ' * lapis: CoreAnimation\'s software renderer and the surfaces it is handed (apply.py 20). Called every 2 s (lapis\n'
         ' * tick): QuartzCore\'s page is backboardd\'s once it draws, and one read from storage again is mended again.\n'
         ' */\n'
         '#define LAPIS_CA_PUSH_MISS\t0x18434f8c4ULL\t/* CA::OGL::Context::push_surface, the surface not in the list */\n'
         'void lapis_ca_fix(void);\n'
         '\n'
         'void\n'
         'lapis_ca_fix(void)\n'
         '{\n'
         '\tstatic const uint32_t was[4] = { 0xd0336768, 0xf946a508, 0xb100051f, 0x54000b01 };\n'
         '\t/* mov x0, x21 (the context); mov x1, x20 (the surface); bl Context::track_surface (0x1843f5ec8); b 0x18434f8fc */\n'
         '\tstatic const uint32_t now[4] = { 0xaa1503e0, 0xaa1403e1, 0x9402997f, 0x1400000b };\n'
         '\tstatic unsigned said, fixes, on = 2;\n'
         '\ttask_t task, found = TASK_NULL;\n'
         '\tvm_shared_region_t region;\n'
         '\tuint32_t *words;\n'
         '\tuint64_t va;\n'
         '\tppnum_t pn;\n'
         '\n'
         '\tif (on == 2) {\n'
         '\t\tif (!PE_parse_boot_argn("lapiscafix", &on, sizeof(on))) {\n'
         '\t\t\ton = 1;\n'
         '\t\t}\n'
         '\t}\n'
         '\tif (on == 0) {\n'
         '\t\treturn;\n'
         '\t}\n'
         '\tlck_mtx_lock(&tasks_threads_lock);\n'
         '\tqueue_iterate(&tasks, task, task_t, tasks) {\n'
         '\t\tvoid *p = get_bsdtask_info(task);\n'
         '\n'
         '\t\tif (p != NULL && strcmp(proc_name_address(p), "backboardd") == 0) {\n'
         '\t\t\ttask_reference(task);\n'
         '\t\t\tfound = task;\n'
         '\t\t\tbreak;\n'
         '\t\t}\n'
         '\t}\n'
         '\tlck_mtx_unlock(&tasks_threads_lock);\n'
         '\tif (found == TASK_NULL) {\n'
         '\t\treturn;\n'
         '\t}\n'
         '\tregion = vm_shared_region_get(found);\n'
         '\tif (region == NULL) {\n'
         '\t\ttask_deallocate(found);\n'
         '\t\treturn;\n'
         '\t}\n'
         '\tva = LAPIS_CA_PUSH_MISS + region->sr_slide;\n'
         '\tvm_shared_region_deallocate(region);\n'
         '\tpn = pmap_find_phys(get_task_pmap(found), (addr64_t)va);\n'
         '\ttask_deallocate(found);\n'
         '\tif (pn == 0) {\n'
         '\t\treturn;\t\t/* (not in memory yet) */\n'
         '\t}\n'
         '\twords = (uint32_t *)phystokv(((pmap_paddr_t)ptoa(pn)) + (va & PAGE_MASK));\n'
         '\tif (memcmp(words, now, sizeof(now)) == 0) {\n'
         '\t\treturn;\n'
         '\t}\n'
         '\tif (memcmp(words, was, sizeof(was)) != 0) {\n'
         '\t\tif (said++ < 2) {\n'
         '\t\t\tprintf("lapis: CoreAnimation fix: %#llx holds %08x %08x, not the code expected; left alone\\n", va, words[0],\n'
         '\t\t\t    words[1]);\n'
         '\t\t}\n'
         '\t\treturn;\n'
         '\t}\n'
         '\tmemcpy(words, now, sizeof(now));\n'
         '\tcache_sync_page(pn);\n'
         '\tprintf("lapis: CoreAnimation\'s software renderer tracks the surfaces it is handed (push_surface at %#llx, %u)\\n", va,\n'
         '\t    ++fixes);\n'
         '}\n'
         '\n')
    edit(root, 'osfmk/arm64/loader_return.c', '\tprintf("lapis tick %u\\n", ++n);\n',
         '\t{\t/* lapis: CoreAnimation\'s software renderer (user_exception_trace.c, apply.py 20) */\n'
         '\t\textern void lapis_ca_fix(void);\n'
         '\t\tlapis_ca_fix();\n'
         '\t}\n', before=False)

    # k74: no more crashes, but Safari's pages stay blank: WebContent's JavaScript JIT writes arm64e code, and its PAC
    # branches and returns (BLRAA, RETAA...) are not instructions on this phone's cores (ARMv8.2): every one traps to
    # a64emu -- over a million in one page load. No JIT for WebKit's processes, as for a process without the
    # dynamic-codesigning entitlement: JavaScriptCore's ExecutableAllocator finds no pool and runs JavaScript in its
    # interpreter (the shared cache's own code). Boot-arg lapisjit=1 gives the JIT back.
    edit(root, 'bsd/kern/kern_mman.c', '\t/* Entitlement check against code signing monitor */\n\tif ((flags & MAP_JIT) && (vm_map_csm_allow_jit(user_map) != KERN_SUCCESS)) {\n',
         '\tif (flags & MAP_JIT) {\t/* lapis: no JIT for WebKit, whose arm64e code traps here (apply.py 20) */\n'
         '\t\tstatic int jit = -1;\n'
         '\t\tstatic unsigned said;\n'
         '\n'
         '\t\tif (jit < 0 && !PE_parse_boot_argn("lapisjit", &jit, sizeof(jit))) {\n'
         '\t\t\tjit = 0;\n'
         '\t\t}\n'
         '\t\tif (jit == 0 && strncmp(proc_best_name(p), "com.apple.WebKit", 16) == 0) {\n'
         '\t\t\tif (said++ < 4) {\n'
         '\t\t\t\tprintf("lapis: %s[%d] asks for JIT memory: refused, JavaScript runs in the interpreter\\n",\n'
         '\t\t\t\t    proc_best_name(p), proc_pid(p));\n'
         '\t\t\t}\n'
         '\t\t\treturn EPERM;\n'
         '\t\t}\n'
         '\t}\n')
    # The exits by a signal and the aborts with a reason went to the loader's log only: to the console too (sweetlog).
    edit(root, 'bsd/kern/kern_exit.c', '\t\tloader_log_line(line);\n\t}\n\n\tKERNEL_DEBUG_CONSTANT(BSDDBG_CODE(DBG_BSD_PROC, BSD_PROC_EXITREASON_CREATE)',
         '\t\tprintf("%s", line);\t/* lapis: the abort\'s reason in sweetlog too (apply.py 20) */\n')
    edit(root, 'bsd/kern/kern_mman.c', '#include <os/overflow.h>\n',
         '#include <pexpert/pexpert.h>\t/* lapis: PE_parse_boot_argn, for lapisjit (apply.py 20) */\n')
    edit(root, 'bsd/kern/kern_exit.c', '\t\tloader_log_line(line);\n\t}\n\n#if DEVELOPMENT || DEBUG\n',
         '\t\tprintf("%s", line);\t/* lapis: in sweetlog too (apply.py 20) */\n')

    # 17: the display draws an XR10 layer: with metal=1 the window server's surfaces are BGRA10_XR ('&w4a', 8 bytes
    # a pixel) and show() draws 4-byte layers alone -- g4c..g4e: every frame drawn by the GPU, a black panel
    fb = 'iokit/Kernel/MiniIOMobileFramebuffer.cpp'
    edit(root, fb, '\n/* A swap\'s surfaces onto the panel, once the GPU is done with them. */\nvoid\nIOMobileFramebuffer::show(',
         '\n/*\n'
         ' * lapis: an extended-range layer (\'&w4a\', 8 bytes a pixel) made a 4-byte one the panel takes: converted into a BGRA\n'
         ' * surface of the kernel\'s, kept while the size stays (apply.py 17). The window server draws the screen in it with\n'
         ' * Metal; on the Mali liblapis_gallium keeps that format as 16-bit unorm, R G B A, plain 0..1 colours: what is read\n'
         ' * here, each channel\'s top byte.\n'
         ' */\n'
         'static MiniIOSurface * gLapisXR;\n'
         'static uint8_t gLapisXRLevel[65536];\n'
         'static bool gLapisXRLevelMade;\n'
         '\n'
         'static MiniIOSurface *\n'
         'lapisXRLayer(MiniIOSurface * s)\n'
         '{\n'
         '\tuint32_t w = s->info.width, h = s->info.height, stride = s->info.bytesPerRow;\n'
         '\n'
         '\tif (s->info.pixelFormat != FOURCC(\'&\', \'w\', \'4\', \'a\')) {\n'
         '\t\treturn NULL;\n'
         '\t}\n'
         '\t/* (the maker\'s numbers: bytesPerElement and planeCount as it gave them, the rows the test) */\n'
         '\tif (w == 0 || h == 0 || stride < w * 8 || !s->holds((uint64_t) (h - 1) * stride, (uint64_t) w * 8)) {\n'
         '\t\tstatic unsigned said;\n'
         '\n'
         '\t\tif (said++ < 4) {\n'
         '\t\t\tprintf("MiniIOMobileFramebuffer: lapis: XR10 surface %u not drawn: %ux%u, %u a row, %u bytes an element, %u planes, "\n'
         '\t\t\t    "offset %u, %llu bytes\\n", s->sid, w, h, stride, s->info.bytesPerElement, s->info.planeCount, s->info.offset,\n'
         '\t\t\t    (unsigned long long) s->info.allocSize);\n'
         '\t\t}\n'
         '\t\treturn NULL;\n'
         '\t}\n'
         '\tif (!gLapisXRLevelMade) {\n'
         '\t\tfor (uint32_t v = 0; v < 65536; v++) {\n'
         '\t\t\tuint32_t e = (v >> 10) & 31, m = v & 1023, level;\n'
         '\n'
         '\t\t\tif ((v & 0x8000) != 0 || e == 0) {\n'
         '\t\t\t\tlevel = 0;                      /* negative, zero, denormal: black */\n'
         '\t\t\t} else if (e >= 15) {\n'
         '\t\t\t\tlevel = 255;                    /* 1.0 and over (and inf, NaN) */\n'
         '\t\t\t} else {\n'
         '\t\t\t\tuint32_t shift = 10 + (15 - e);  /* (1024 + m) / 2^shift is the value, below 1 */\n'
         '\t\t\t\tlevel = ((1024 + m) * 255 + (1u << (shift - 1))) >> shift;\n'
         '\t\t\t}\n'
         '\t\t\tgLapisXRLevel[v] = (uint8_t) (level > 255 ? 255 : level);\n'
         '\t\t}\n'
         '\t\tgLapisXRLevelMade = true;\n'
         '\t}\n'
         '\tif (gLapisXR == NULL || gLapisXR->info.width != w || gLapisXR->info.height != h) {\n'
         '\t\tif (gLapisXR != NULL) {\n'
         '\t\t\tMiniIOSurfaceDrop(gLapisXR);\n'
         '\t\t}\n'
         '\t\tgLapisXR = MiniIOSurfaceCreateSimple(w, h, FOURCC(\'B\', \'G\', \'R\', \'A\'));\n'
         '\t\tif (gLapisXR == NULL) {\n'
         '\t\t\treturn NULL;\n'
         '\t\t}\n'
         '\t\tprintf("MiniIOMobileFramebuffer: lapis: XR10 layers (%ux%u) drawn through a BGRA copy\\n", w, h);\n'
         '\t}\n'
         '\tuint64_t lapisXRBegan = mach_absolute_time();\n'
         '\tconst uint8_t * in = s->pixels();\n'
         '\tuint8_t * out = gLapisXR->pixels();\n'
         '\tuint32_t ostride = gLapisXR->info.bytesPerRow;\n'
         '\tfor (uint32_t y = 0; y < h; y++) {\n'
         '\t\tconst uint64_t * row = (const uint64_t *) (in + (size_t) y * stride);\n'
         '\t\tuint32_t * to = (uint32_t *) (out + (size_t) y * ostride);\n'
         '\t\tfor (uint32_t x = 0; x < w; x++) {\n'
         '\t\t\tuint64_t p = row[x];\n'
         '\t\t\tto[x] = (uint32_t) (p >> 56) << 24 | (uint32_t) ((p >> 8) & 0xff) << 16 | (uint32_t) ((p >> 24) & 0xff) << 8 |\n'
         '\t\t\t    (uint32_t) ((p >> 40) & 0xff);\n'
         '\t\t}\n'
         '\t}\n'
         '\t{\t/* what the conversion costs: every 150 frames, the average (lapis G4) */\n'
         '\t\tstatic uint64_t spent, count;\n'
         '\t\tuint64_t ns;\n'
         '\n'
         '\t\tabsolutetime_to_nanoseconds(mach_absolute_time() - lapisXRBegan, &ns);\n'
         '\t\tspent += ns;\n'
         '\t\tif (++count % 150 == 0) {\n'
         '\t\t\tprintf("MiniIOMobileFramebuffer: lapis: XR10 conversion: %llu frames, %llu us a frame\\n",\n'
         '\t\t\t    (unsigned long long) count, (unsigned long long) (spent / count / 1000));\n'
         '\t\t}\n'
         '\t}\n'
         '\t{\t/* the first frames: what the pixels hold (lapis G4) */\n'
         '\t\tstatic unsigned frames;\n'
         '\n'
         '\t\tframes++;\n'
         '\t\tstatic unsigned told;\n'
         '\t\tif ((frames <= 3 || frames % 30 == 0) && told++ < 40) {\n'
         '\t\t\tuint32_t lit = 0, n = 0;\n'
         '\t\t\tconst uint64_t * mid = (const uint64_t *) (in + (size_t) (h / 2) * stride);\n'
         '\t\t\tconst uint64_t * top = (const uint64_t *) (in + (size_t) (h / 8) * stride);\n'
         '\n'
         '\t\t\tfor (uint32_t y = 0; y < h; y += 16) {\n'
         '\t\t\t\tconst uint32_t * to = (const uint32_t *) (out + (size_t) y * ostride);\n'
         '\t\t\t\tfor (uint32_t x = 0; x < w; x += 16, n++) {\n'
         '\t\t\t\t\tlit += (to[x] & 0xffffff) != 0;\n'
         '\t\t\t\t}\n'
         '\t\t\t}\n'
         '\t\t\tprintf("MiniIOMobileFramebuffer: lapis: XR10 surface %u frame %u: %u of %u samples not black; middle %#llx -> %#x, "\n'
         '\t\t\t    "top %#llx -> %#x, corner %#llx\\n", s->sid, frames, lit, n, (unsigned long long) mid[w / 2],\n'
         '\t\t\t    ((const uint32_t *) (out + (size_t) (h / 2) * ostride))[w / 2], (unsigned long long) top[w / 2],\n'
         '\t\t\t    ((const uint32_t *) (out + (size_t) (h / 8) * ostride))[w / 2], (unsigned long long) ((const uint64_t *) in)[0]);\n'
         '\t\t}\n'
         '\t}\n'
         '\treturn gLapisXR;\n'
         '}\n')
    # 19: what a 4-byte layer holds, every 30th frame (the first 40): with the gamut sRGB (g4zk) the window server's
    # frames are BGRA, drawn by the GPU, and the phone showed only the Apple logo while 12 000 of them were swapped.
    edit(root, fb, '\t\t\tdrawLayer(s, src, dst);\n',
         '\t\t\t{\t/* lapis: a BGRA layer\'s pixels sampled (apply.py 19) */\n'
         '\t\t\t\tstatic unsigned frames, said;\n'
         '\t\t\t\tconst uint8_t * px = s->pixels();\n'
         '\t\t\t\tuint32_t w = s->info.width, h = s->info.height, stride = s->info.bytesPerRow;\n'
         '\n'
         '\t\t\t\tif (layer == 0 && ++frames % 30 < 3 && said < 90 && px != NULL && h != 0 &&\n'
         '\t\t\t\t    s->holds((uint64_t) (h - 1) * stride, (uint64_t) w * 4)) {\n'
         '\t\t\t\t\tunsigned lit = 0, opaque = 0, n = 0;\n'
         '\n'
         '\t\t\t\t\tsaid++;\n'
         '\t\t\t\t\tfor (uint32_t y = 0; y < h; y += 16) {\n'
         '\t\t\t\t\t\tconst uint32_t * row = (const uint32_t *) (px + (size_t) y * stride);\n'
         '\t\t\t\t\t\tfor (uint32_t x = 0; x < w; x += 16, n++) {\n'
         '\t\t\t\t\t\t\tlit += (row[x] & 0xffffff) != 0;\n'
         '\t\t\t\t\t\t\topaque += (row[x] >> 24) == 0xff;\n'
         '\t\t\t\t\t\t}\n'
         '\t\t\t\t\t}\n'
         '\t\t\t\t\tprintf("MiniIOMobileFramebuffer: lapis: BGRA surface %u frame %u: %u of %u samples not black, %u opaque; "\n'
         '\t\t\t\t\t    "middle %#x, top %#x, low %#x\\n", s->sid, frames, lit, n, opaque,\n'
         '\t\t\t\t\t    ((const uint32_t *) (px + (size_t) (h / 2) * stride))[w / 2],\n'
         '\t\t\t\t\t    ((const uint32_t *) (px + (size_t) (h / 8) * stride))[w / 2],\n'
         '\t\t\t\t\t    ((const uint32_t *) (px + (size_t) (h * 7 / 8) * stride))[w / 2]);\n'
         '\t\t\t\t}\n'
         '\t\t\t}\n')
    # 18: touch_lat=1's "tl:" lines (the swaps, the refreshes told to the window server, vsync on/off, the touches)
    # go to the loader's log alone, which nothing saves here: into the console too, so the sweetlog has them (G4: the
    # window server stops answering touch once a transition starts with metal=1).
    edit(root, 'bsd/dev/board/input.c', '\tloader_log_line(line);\n',
         '\tprintf("%s", line);\t/* lapis: into the sweetlog too (apply.py 18) */\n', before=False)
    edit(root, fb, '\t\tif (s->info.bytesPerElement == 4 && s->info.planeCount == 0 && fOver) {\n',
         '\t\t{\t/* lapis: an XR10 layer through its BGRA copy (apply.py 17) */\n'
         '\t\t\tMiniIOSurface * xr = lapisXRLayer(s);\n'
         '\n'
         '\t\t\tif (xr != NULL) {\n'
         '\t\t\t\ts = xr;\n'
         '\t\t\t}\n'
         '\t\t}\n')

    # 23: memory with the GPU on (k204-k208): MiniIOSurface says who looks up preview-sized surfaces; ramfs reports its
    # biggest directories and files with the memory line and takes its pages from the private data range first (its
    # single pages had fragmented the shared range the GPU's full-screen buffers come from); LapisGPU (copied above)
    # waits up to a second for memory. One patch over the files as the steps above leave them.
    lapis_memory(root)
    # 24 (k286): en1 (the modem's data, lapis_cell.c) in the registry as an Ethernet interface, as en0 is as a radio:
    # configd lists only interfaces it finds as IONetworkInterface objects, and runs DHCP only on those (k285: en1 up,
    # never asked). HakiosEthernetStart() in BoardWLAN.cpp; net.c calls it for a link that is not a radio.
    lapis_cell_iokit(root)


def lapis_cell_iokit(root):
    edit(root, 'iokit/Kernel/BoardWLAN.cpp', '/* Once, when the interface of a radio exists. */\n',
         '/* lapis: an Ethernet interface (en1, the modem\'s data) in the registry: a controller and its interface (apply.py 24) */\n'
         'extern "C" void HakiosEthernetStart(const char * interface, const uint8_t * address);\n'
         '\n'
         'void\n'
         'HakiosEthernetStart(const char * interface, const uint8_t * address)\n'
         '{\n'
         '\tIOService * platform = IOService::getPlatform();\n'
         '\tIOEthernetController * controller = OSTypeAlloc(IOEthernetController);\n'
         '\tIONetworkInterface * nif = OSTypeAlloc(IONetworkInterface);\n'
         '\tOSData * mac;\n'
         '\tOSNumber * number;\n'
         '\tunsigned long long unit = 0;\n'
         '\n'
         '\tif (platform == NULL || controller == NULL || nif == NULL || !controller->init() || !nif->init()) {\n'
         '\t\tOSSafeReleaseNULL(controller);\n'
         '\t\tOSSafeReleaseNULL(nif);\n'
         '\t\tIOLog("HakiosEthernet: %s: cannot create the services\\n", interface);\n'
         '\t\treturn;\n'
         '\t}\n'
         '\tif ((mac = OSData::withBytes(address, 6)) != NULL) {\n'
         '\t\tcontroller->setProperty("IOMACAddress", mac);\n'
         '\t\tmac->release();\n'
         '\t}\n'
         '\tcontroller->setProperty("IOBuiltin", true);\n'
         '\tcontroller = (IOEthernetController *) publish(controller, platform, "HakiosEthernetController");\n'
         '\tif (controller == NULL) {\n'
         '\t\tnif->release();\n'
         '\t\tIOLog("HakiosEthernet: %s: the controller did not start\\n", interface);\n'
         '\t\treturn;\n'
         '\t}\n'
         '\tnif->setProperty("IOInterfaceName", interface);\n'
         '\tnif->setProperty("BSD Name", interface);\n'
         '\tnif->setProperty("IOInterfaceNamePrefix", "en");\n'
         '\tif ((number = OSNumber::withNumber(6ULL, 32)) != NULL) {\n'
         '\t\tnif->setProperty("IOInterfaceType", number);\n'
         '\t\tnumber->release();\n'
         '\t}\n'
         '\tfor (const char * digit = interface + 2; *digit >= \'0\' && *digit <= \'9\'; digit++) {\n'
         '\t\tunit = unit * 10 + (unsigned long long) (*digit - \'0\');\n'
         '\t}\n'
         '\tif ((number = OSNumber::withNumber(unit, 32)) != NULL) {\n'
         '\t\tnif->setProperty("IOInterfaceUnit", number);\n'
         '\t\tnumber->release();\n'
         '\t}\n'
         '\tnif->setProperty("IOBuiltin", true);\n'
         '\tif (publish(nif, controller, "HakiosEthernet") == NULL) {\n'
         '\t\tIOLog("HakiosEthernet: %s: the service did not start\\n", interface);\n'
         '\t} else {\n'
         '\t\tIOLog("HakiosEthernet: %s is in the registry\\n", interface);\n'
         '\t\tnif->release();\n'
         '\t}\n'
         '\tcontroller->release();\n'
         '}\n'
         '\n')
    edit(root, 'bsd/dev/board/net.c',
         'extern void HakiosWLANStart(const char *interface, const uint8_t *address);  /* iokit/Kernel/BoardWLAN.cpp */\n',
         'extern void HakiosEthernetStart(const char *interface, const uint8_t *address);\t/* lapis: (apply.py 24) */\n',
         before=False)
    edit(root, 'bsd/dev/board/net.c',
         '\t\tprintf("net: en%u attached on %s, address %02x:%02x:%02x:%02x:%02x:%02x, link %s\\n", unit, link->name, address[0],\n',
         '\t\tHakiosEthernetStart(uniqueid + 7, address);\t/* lapis: en1 for configd (apply.py 24) */\n')


def lapis_memory(root):
    marker = os.path.join(root, 'bsd/miscfs/ramfs/ramfs.c')
    with open(marker) as f:
        if 'ramfs_report_big' in f.read():
            print('apply.py: lapis_memory_k208.patch already in')
            return
    patch = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'lapis_memory_k208.patch')
    subprocess.run(['patch', '-p1', '-s', '-d', root, '-i', patch], check=True)
    print('apply.py: lapis_memory_k208.patch applied')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])

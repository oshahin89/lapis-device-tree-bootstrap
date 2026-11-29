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


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])

#!/usr/bin/env python3
"""Extend the K441 control program without changing its existing modes."""
from pathlib import Path
import sys

out = Path(sys.argv[1])
base = Path("artifacts/.gpu-k441-txf.jJJhyL")
source = (base / "lapis_content_test.m").read_text()


def edit(old, new):
    global source
    if source.count(old) != 1:
        raise ValueError(f"Unexpected K441 context {old!r}")
    source = source.replace(old, new)


edit('#include "mip_near2_bc.h"', '#include "mip_near2_bc.h"\n#include "k442_blur_near_bc.h"\n#include "k442_blur_linear_bc.h"')
edit('{ "mip_near2", 1, mip_near2_bc, sizeof(mip_near2_bc) },',
     '{ "mip_near2", 1, mip_near2_bc, sizeof(mip_near2_bc) },\n'
     '\t\t\t{ "k442_blur_near", 1, k442_blur_near_bc, sizeof(k442_blur_near_bc) },\n'
     '\t\t\t{ "k442_blur_linear", 1, k442_blur_linear_bc, sizeof(k442_blur_linear_bc) },')
edit("static bool\nmip_pixels(", Path(__file__).with_name("filtered-controls.h").read_text() + "\nstatic bool\nmip_pixels(")
edit('if (strcmp(mode, "--mip-fetch") == 0)', '''if (!strcmp(mode, "--filtered-rebase"))
			return filtered_rebase(device, library) == 0x3f ? 0 : 1;
		if (!strcmp(mode, "--filtered-chain"))
			return filtered_chain(device, library) == 0xff ? 0 : 1;
		if (strcmp(mode, "--mip-fetch") == 0)''')
edit('''"--lod-17", "--lod-18", "--lod-19", "--lod-20",
		"--lod-21", "--lod-22", "--lod-23", "--lod-24",
		"--mip-fetch", "--mip-chain", "--lod-12", "--lod-13", "--lod-14",
		"--lod-15", "--lod-16", "--native-control", "--store-only",
		"--rt2-bgra", "--rt2-xr", NULL''', '''"--mip-fetch", "--mip-chain", "--filtered-rebase", "--filtered-chain",
		"--lod-12", "--lod-13", "--lod-14", "--lod-15", "--lod-16",
		"--native-control", "--store-only", "--rt2-bgra", "--rt2-xr", NULL''')
edit('''		if (i < 8)
			printf("K439R %02u mip=%u tex=%u samp=0 clamp=0/%u near=%u lod=1 pixels=pending\\n",
			    i, 17 + i, i / 4, (i & 2) ? 2 : 0, i & 1);
''', '')
edit('K439R 31 K441 production Valhall TEX_FETCH table=7', 'K439R 31 K442 K441 table=7 live-view trace and filtered controls')
edit('K439R 30 fetch near=%u', 'K442 ORIGINAL fetch near=%u')
edit('K439R %02u chain near=%u', 'K442 ORIGINAL chain record=%02u near=%u')
edit('if (argc != 2 || (lod_case_index', 'if (argc != 2 || (strcmp(argv[1], "--filtered-rebase") && strcmp(argv[1], "--filtered-chain") && lod_case_index')
(out / "lapis_content_test.m").write_text(source)

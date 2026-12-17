#!/usr/bin/env python3
"""Schedule 19 independent production and regression checks over K440."""
from pathlib import Path
import sys

base = Path("artifacts/.gpu-k440-fetch.LmyPhf")
out = Path(sys.argv[1])
source = (base / "lapis_content_test.m").read_text()


def edit(old, new):
    global source
    if source.count(old) != 1:
        raise ValueError(f"K440 diagnostic context changed: {old!r}")
    source = source.replace(old, new)


edit('''"--mip-fetch", "--mip-fetch-near", "--mip-chain", "--mip-chain-near",
		"--lod-09", "--lod-10", "--lod-11", "--lod-12",
		"--lod-16", "--native-control", "--store-only", NULL''', '''"--mip-fetch", "--mip-chain", "--lod-12", "--lod-13", "--lod-14",
		"--lod-15", "--lod-16", "--native-control", "--store-only",
		"--rt2-bgra", "--rt2-xr", NULL''')
edit('if (sampler) printf("K439R 30 fetch near=1 lod0-2-pass-mask=%x\\n", mask);',
     'printf("K439R 30 fetch near=%u lod0-2-pass-mask=%x\\n", sampler != nil, mask);')
edit('while (left) left = sleep(left);',
     'while (left) left = sleep(left);\n\tputs("K439R 31 K441 production Valhall TEX_FETCH table=7");')
(out / "lapis_content_test.m").write_text(source)

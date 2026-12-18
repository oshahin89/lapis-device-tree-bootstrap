#!/usr/bin/env python3
from pathlib import Path
import sys

out = Path(sys.argv[1])
base = Path("artifacts/.gpu-k442-live-views.7I17Ng")
source = (base / "lapis_content_test.m").read_text()
here = Path(__file__).resolve().parent


def edit(old,new):
    global source
    if source.count(old) != 1:
        raise ValueError(f"Unexpected K442 context {old!r}")
    source = source.replace(old,new)


edit("static bool\nmip_pixels(", (here/"extra-controls.h").read_text()+"\nstatic bool\nmip_pixels(")
edit("static bool\nmip_case(", (here/"repeat-fetch.h").read_text()+"\nstatic bool\nmip_case(")
edit('if (!strcmp(mode, "--filtered-rebase"))\n\t\t\treturn filtered_rebase(device, library) == 0x3f ? 0 : 1;',
     '''if (!strcmp(mode, "--filtered-rebase")) {
			const unsigned mask = filtered_rebase(device, library);
			const bool contract = view_contract(device, library);
			printf("K439R 29 rebase mask=%02x view-contract=%u\\n",mask,contract);
			return mask == 0x3f && contract ? 0 : 1;
		}
		if (!strcmp(mode, "--filtered-full-range"))
			return filtered_full_range(device,library) == 15 ? 0 : 1;
		if (!strcmp(mode, "--mip-fetch-repeat") || !strcmp(mode, "--mip-fetch-reverse"))
			return mip_fetch_sequence(device,library,!strcmp(mode,"--mip-fetch-reverse")) == 31 ? 0 : 1;''')
edit('"--mip-fetch", "--mip-chain", "--filtered-rebase", "--filtered-chain",',
     '"--mip-fetch", "--mip-fetch-repeat", "--mip-fetch-reverse", "--mip-chain",\n'
     '\t\t"--filtered-full-range", "--filtered-rebase", "--filtered-chain",')
edit('K439R 31 K442 K441 table=7 live-view trace and filtered controls',
     'K439R 31 K443 native 2D views table=7 plus first-use and CPU LOD trace')
edit('strcmp(argv[1], "--filtered-rebase") && strcmp(argv[1], "--filtered-chain") && lod_case_index',
     'strcmp(argv[1], "--filtered-full-range") && strcmp(argv[1], "--mip-fetch-repeat") &&\n'
     '\t    strcmp(argv[1], "--mip-fetch-reverse") && strcmp(argv[1], "--filtered-rebase") && strcmp(argv[1], "--filtered-chain") && lod_case_index')
(out/"lapis_content_test.m").write_text(source)

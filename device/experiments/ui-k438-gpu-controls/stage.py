#!/usr/bin/env python3
"""Stage K438's diagnostic executable from the verified K437 source."""

from pathlib import Path
import re
import sys

baseline, output = map(Path, sys.argv[1:])
source = (baseline / "lapis_content_test.m").read_text()
sampler_air = (baseline / "lod_fetch0.ll").read_text().replace(
    "lod_fetch0", "lod_matrix_fetch1"
).replace('!"air.texture", !"air.location_index", i32 0',
          '!"air.texture", !"air.location_index", i32 1')
(output / "lod_matrix_fetch1.ll").write_text(sampler_air)


def replace(old, new):
    global source
    if source.count(old) != 1:
        raise ValueError(f"Unexpected K437 source around {old!r}")
    source = source.replace(old, new)


replace("return i < 17 ? i : -1;", "return i < 25 ? i : -1;")
replace(
    '\t};\n\tMTLSamplerDescriptor *sd=',
    '\n'.join(
        f'\t\t{{@"{shader}",{slot},true,true,true,1,0x3400}},'
        for slot, shader in enumerate(("lod_fetch0", "lod_matrix_fetch1"))
        for _ in range(4)
    ) + '\n\t};\n\tMTLSamplerDescriptor *sd=',
)
replace(
    'sd.normalizedCoordinates=YES;',
    '''sd.normalizedCoordinates=YES;
	if (i >= 17) {
		const unsigned variant = i - 17;
		sd.mipFilter = (variant & 1) ? MTLSamplerMipFilterNearest : MTLSamplerMipFilterNotMipmapped;
		sd.lodMaxClamp = (variant & 2) ? 2 : 0;
		printf("LOD MATRIX case=%u texture_slot=%u requested_sampler_slot=0 clamp=0/%.0f mip=%s request_lod=1\\n",
		    i, variant / 4, (double)sd.lodMaxClamp,
		    (variant & 1) ? "nearest" : "none");
	}''',
)
replace("sizeof(tests[0]) == 17", "sizeof(tests[0]) == 25")
replace(
    '\t\tif(tests[i].permissive) [e setFragmentSamplerState:wide atIndex:tests[i].slot];',
    '''		if (tests[i].permissive) {
			if (!wide) {
				fprintf(stderr, "FAIL setup explicit sampler case=%u\\n", i);
				return false;
			}
			[e setFragmentSamplerState:wide atIndex:i >= 17 ? 0 : tests[i].slot];
		}''',
)
replace('#include "lod_fetch1_bc.h"', '#include "lod_fetch1_bc.h"\n#include "lod_matrix_fetch1_bc.h"')
replace(
    '{ "lod_fetch1", 1, lod_fetch1_bc, sizeof(lod_fetch1_bc) },',
    '{ "lod_fetch1", 1, lod_fetch1_bc, sizeof(lod_fetch1_bc) },\n'
    '\t\t\t{ "lod_matrix_fetch1", 1, lod_matrix_fetch1_bc, sizeof(lod_matrix_fetch1_bc) },',
)
replace(
    'static int\nrun_suite(const char *mode)',
    'enum { GPU_INIT_FAILED = 3 };\n\nstatic int\nrun_suite(const char *mode)',
)
replace(
    'fprintf(stderr, "FAIL setup HakiosMetalDevice initializer returned nil\\n");\n\t\t\treturn 1;',
    'fprintf(stderr, "FAIL setup HakiosMetalDevice initializer returned nil\\n");\n\t\t\treturn GPU_INIT_FAILED;',
)
modes = [
    *(f"--lod-{i:02d}" for i in range(17, 25)),
    *(f"--lod-{i:02d}" for i in range(7, 12)),
    "--lod-12", "--lod-16", "--native-control", "--store-only", "--mip-fetch", "--mip-chain",
]
match = re.search(r'const char \*const modes\[\] = \{[^\n]+\};', source)
replace(match[0], 'const char *const modes[] = {\n\t\t' +
        ',\n\t\t'.join(', '.join(f'"{mode}"' for mode in modes[i:i+4])
                    for i in range(0, len(modes), 4)) + ', NULL\n\t};')
replace(
    'if (rc) failed = 1;',
    '''if (rc) failed = 1;
			if (rc == GPU_INIT_FAILED) {
				printf("K438 GPU INIT FAILED %s\\n", modes[i]);
				for (unsigned j = i + 1; modes[j]; ++j)
					printf("K438 SKIP %s after GPU initialization failure\\n", modes[j]);
				break;
			}''',
)
(output / "lapis_content_test.m").write_text(source)

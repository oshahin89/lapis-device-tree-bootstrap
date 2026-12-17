#!/usr/bin/env python3
"""Stage isolated explicit-fetch diagnostics over the verified K439 fixture."""
from pathlib import Path
import shutil
import sys

out = Path(sys.argv[1])
k438 = Path("artifacts/.gpu-k438-sampler-matrix.jRejVi")
k439 = Path("artifacts/.gpu-k439-display.4V7UOy")


def replace(text, original, updated, count=1):
    if text.count(original) != count:
        raise ValueError(f"Unexpected K439 source context: {original}")
    return text.replace(original, updated)


for source in (*k438.glob("*.ll"), *k439.glob("*.h")):
    shutil.copyfile(source, out / source.name)
kernels = []
headers = []
entries = []
for level in range(3):
    name = f"mip_read{level}"
    assisted = f"mip_near{level}"
    text = (out / f"{name}.ll").read_text().replace(name, assisted)
    text = replace(text, "%position, ptr addrspace(1) %texture) {",
                   "%position, ptr addrspace(1) %texture, ptr addrspace(2) %sampler) {")
    text = replace(text, "!5 = !{!6, !7}", "!5 = !{!6, !7, !8}")
    text += ('!8 = !{i32 2, !"air.sampler", !"air.location_index", i32 0, '
             'i32 1, !"air.arg_type_name", !"sampler", !"air.arg_name", !"sampler"}\n')
    (out / f"{assisted}.ll").write_text(text)
    kernels.append(assisted)
    headers.append(f'#include "{assisted}_bc.h"')
    entries.append(f'\t\t\t{{ "{assisted}", 1, {assisted}_bc, sizeof({assisted}_bc) }},')

build = (k438 / "build-staged.sh").read_text()
build = replace(build, "mip_read2; do", f"mip_read2 {' '.join(kernels)}; do")
build = replace(build, "mip_read*|lod_*", "mip_read*|mip_near*|lod_*")
(out / "build-staged.sh").write_text(build)

source = (k439 / "lapis_content_test.m").read_text()
def edit(original, updated, count=1):
    global source
    source = replace(source, original, updated, count)

edit('#include "mip_read2_bc.h"', '#include "mip_read2_bc.h"\n' + "\n".join(headers))
edit('\t\t\t{ "mip_read2", 1, mip_read2_bc, sizeof(mip_read2_bc) },',
     '\t\t\t{ "mip_read2", 1, mip_read2_bc, sizeof(mip_read2_bc) },\n' + "\n".join(entries))
edit("id<MTLTexture> input, id<MTLRenderPipelineState> shader)",
     "id<MTLTexture> input, id<MTLRenderPipelineState> shader, id<MTLSamplerState> sampler)")
edit("[enc setFragmentTexture:input atIndex:0];\n\t[enc drawPrimitives",
     "[enc setFragmentTexture:input atIndex:0];\n\tif (sampler) [enc setFragmentSamplerState:sampler atIndex:0];\n\t[enc drawPrimitives")
edit("mip_fetch(id<MTLDevice> device, id<MTLLibrary> library)",
     "mip_fetch(id<MTLDevice> device, id<MTLLibrary> library, id<MTLSamplerState> sampler)")
edit('NSString *name = [NSString stringWithFormat:@"mip_read%u", level];',
     'NSString *name = [NSString stringWithFormat:@"mip_%s%u", sampler ? "near" : "read", level];')
edit("mip_draw(cb, output, 0, input, shader)", "mip_draw(cb, output, 0, input, shader, sampler)")
edit('\t\tok = mip_pixels(output, 0, side / 4, "fetch", level + 1, 1) && ok;',
     '''		const bool passed = mip_pixels(output, 0, side / 4, "fetch", level + 1, 1);
		mask |= (unsigned)passed << level;
		ok = passed && ok;''')
edit('\tfor (unsigned level = 0; level < 3; ++level) {\n\t\tNSString *name',
     '\tunsigned mask = 0;\n\tfor (unsigned level = 0; level < 3; ++level) {\n\t\tNSString *name')
edit('\treturn ok;\n}\n\nstatic bool\nmip_case',
     '\tprintf("K440 FETCH near=%u lod0-2-pass-mask=%x\\n", sampler != nil, mask);\n'
     '\tif (sampler) printf("K439R 30 fetch near=1 lod0-2-pass-mask=%x\\n", mask);\n'
     '\treturn ok;\n}\n\nstatic bool\nmip_case')
edit("mip_case(id<MTLDevice> device, id<MTLLibrary> library, bool aliased, bool split)",
     "mip_case(id<MTLDevice> device, id<MTLLibrary> library, bool aliased, bool split,\n"
     "    id<MTLSamplerState> sampler)")
for level, call in enumerate(("b, 1, a", "c, 2, b", "output, 0, c")):
    edit(f'library, @"mip_read{level}", fmt)', f'library, sampler ? @"mip_near{level}" : @"mip_read{level}", fmt)')
    edit(f"mip_draw(cb, {call}, p{level})", f"mip_draw(cb, {call}, p{level}, sampler)")
edit('''mip_chain(id<MTLDevice> device, id<MTLLibrary> library)
{
	bool ok = true;
	for (unsigned alias = 0; alias < 2; ++alias)
		for (int split = 1; split >= 0; --split)
			@autoreleasepool { ok = mip_case(device, library, alias, split) && ok; }
	return ok;
}''', '''mip_chain(id<MTLDevice> device, id<MTLLibrary> library, id<MTLSamplerState> sampler)
{
	unsigned mask = 0;
	for (unsigned alias = 0; alias < 2; ++alias)
		for (int split = 1; split >= 0; --split)
			@autoreleasepool {
				if (mip_case(device, library, alias, split, sampler))
					mask |= 1u << (alias * 2 + !split);
			}
	printf("K439R %02u chain near=%u distinct-split/batched alias-split/batched-mask=%x\\n",
	    sampler ? 31u : 29u, sampler != nil, mask);
	return mask == 15;
}

static id<MTLSamplerState>
mip_nearest(id<MTLDevice> device)
{
	MTLSamplerDescriptor *desc = [[[MTLSamplerDescriptor alloc] init] autorelease];
	desc.minFilter = desc.magFilter = MTLSamplerMinMagFilterNearest;
	desc.mipFilter = MTLSamplerMipFilterNearest;
	desc.lodMinClamp = 0;
	desc.lodMaxClamp = 2;
	desc.normalizedCoordinates = YES;
	return [[device newSamplerStateWithDescriptor:desc] autorelease];
}''')
edit('return mip_fetch(device, library) ? 0 : 1;', 'return mip_fetch(device, library, nil) ? 0 : 1;')
edit('return mip_chain(device, library) ? 0 : 1;', '''return mip_chain(device, library, nil) ? 0 : 1;
		if (!strcmp(mode, "--mip-fetch-near") || !strcmp(mode, "--mip-chain-near")) {
			id<MTLSamplerState> sampler = mip_nearest(device);
			if (!sampler) {
				puts("FAIL setup test-only NEAREST sampler");
				return 1;
			}
			const bool ok = !strcmp(mode, "--mip-fetch-near") ?
			    mip_fetch(device, library, sampler) : mip_chain(device, library, sampler);
			return ok ? 0 : 1;
		}''')
# Keep the process budget and the original case outcomes. Repeat the
# centered anchors, replacing only two previously passing corner cases.
edit('''"--lod-07", "--lod-08", "--lod-09", "--lod-10",
		"--lod-11", "--lod-12", "--lod-16", "--native-control",
		"--store-only", "--mip-fetch", "--mip-chain", NULL''', '''"--mip-fetch", "--mip-fetch-near", "--mip-chain", "--mip-chain-near",
		"--lod-09", "--lod-10", "--lod-11", "--lod-12",
		"--lod-16", "--native-control", "--store-only", NULL''')
edit('strcmp(argv[1], "--mip-fetch") && strcmp(argv[1], "--mip-chain")))',
     'strcmp(argv[1], "--mip-fetch") && strcmp(argv[1], "--mip-chain") &&\n'
     '\t    strcmp(argv[1], "--mip-fetch-near") && strcmp(argv[1], "--mip-chain-near")))')
if sys.argv[2:] == ["--pattern"]:
    edit("static bool\nlive_buffer_input(",
         Path(__file__).with_name("presentation.h").read_text() + "\nstatic bool\nlive_buffer_input(")
    edit('return boot_isolated();', '''{
		unsigned left = 60;
		while (left) left = sleep(left);
		argv[1] = "--presentation-pattern";
	}''')
    edit('if (argc != 2 || (lod_case_index', 'if (argc != 2 || (strcmp(argv[1], "--presentation-pattern") && lod_case_index')
    edit('if (strcmp(mode, "--mip-fetch") == 0)', '''if (!strcmp(mode, "--presentation-pattern"))
			return run_presentation_control(device, library) ? 0 : 1;
		if (strcmp(mode, "--mip-fetch") == 0)''')
(out / "lapis_content_test.m").write_text(source)

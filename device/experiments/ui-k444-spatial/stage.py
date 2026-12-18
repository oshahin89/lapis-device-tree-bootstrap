#!/usr/bin/env python3
"""Stage oracle-only tests and separate isolated chain children over K443."""
from pathlib import Path
import shutil
import sys

out=Path(sys.argv[1])
root=Path(__file__).resolve().parent
base=Path("artifacts/.gpu-k443-native-views.5xxIxE")
fixtures=Path("artifacts/.gpu-k442-live-views.7I17Ng")
for ll in fixtures.glob("*.ll"):
    shutil.copyfile(ll,out/ll.name)
for kind in ("near","linear"):
    old=f"k442_blur_{kind}"
    new=f"k444_edge_{kind}"
    text=(fixtures/(old+".ll")).read_text().replace(old,new)
    import re
    text,n=re.subn(r"\[i64 (\d+), i64 0\]",lambda m:f"[i64 {int(m[1])|0x49}, i64 0]",text,count=1)
    assert n==1
    (out/(new+".ll")).write_text(text)
build=(fixtures/"build-staged.sh").read_text()
build=build.replace("k442_blur_linear; do","k442_blur_linear k444_edge_near k444_edge_linear; do")
build=build.replace("k442_blur_*","k442_blur_*|k444_edge_*")
(out/"build-staged.sh").write_text(build)
source=(base/"lapis_content_test.m").read_text()


def edit(old,new):
    global source
    if source.count(old)!=1:
        raise ValueError(f"Unexpected K443 fixture context {old!r}")
    source=source.replace(old,new)


edit('#include "k442_blur_linear_bc.h"','#include "k442_blur_linear_bc.h"\n#include "k444_edge_near_bc.h"\n#include "k444_edge_linear_bc.h"\n#include <mach-o/dyld.h>')
edit('static volatile sig_atomic_t lod_checkpoint;\n','')
edit("static unsigned\nfiltered_rebase(", (root/"spatial-test.h").read_text()+"\nstatic unsigned\nfiltered_rebase(")
edit('const uint16_t expected = test == 2 ? 0x3600 : levels[test+1];',
     'const unsigned oracle = test == 2 ? 3 : test+1;')
edit('filtered_pixels(dst,0,16,expected,expected,false,false,"rebase")',
     'spatial_pixels(dst,0,16,zero_expected[oracle],interior_expected[oracle],0,false,false,"rebase")')
edit("id<MTLTexture> a = filtered_texture(dev,1,3,32);\n\tid<MTLTexture> b = alias ? a : filtered_texture(dev,1,3,32);",
     "chain_phase(10);\n\tid<MTLTexture> a = filtered_texture(dev,1,3,32);\n\tid<MTLTexture> b = alias ? a : filtered_texture(dev,1,3,32);\n\tchain_phase(11);")
edit('if (!a || !b || !shader || !q) return false;\n\tfiltered_fill(a,0,0,32,0x3400);',
     'if (!a || !b || !shader || !q) return false;\n\tchain_phase(12);\n\tfiltered_fill(a,0,0,32,0x3400);')
edit('id<MTLTexture> v0 = filtered_view(a,0,1,0);','chain_phase(13);\n\tid<MTLTexture> v0 = filtered_view(a,0,1,0);')
edit('if (!filtered_draw(cb,shader,a,1,v0,0,false,false)) return false;',
     'chain_phase(14);\n\tif (!filtered_draw(cb,shader,a,1,v0,0,false,false)) return false;')
edit('if (!completed(cb,"K442 producer")) return false;','chain_phase(15);\n\t\tif (!completed(cb,"K442 producer")) return false;')
edit('if (!filtered_draw(cb,shader,b,2,v1,0,true,discard) || !completed(cb,"K442 consumer"))\n\t\treturn false;',
     '''chain_phase(16);
	if (!filtered_draw(cb,shader,b,2,v1,0,true,discard)) return false;
	chain_phase(17);
	if (!completed(cb,"K444 consumer")) return false;
	chain_phase(18);''')
edit('const bool source = filtered_pixels(a,1,16,0x3400,0x3400,false,false,"produced-mip");\n\tconst bool dest = filtered_pixels(b,2,8,0x3400,0x3800,true,discard,"partial-mip");',
     '''const bool source = spatial_pixels(a,1,16,k444_chain_producer,NULL,0,false,false,"produced-mip");
	chain_phase(19);
	const bool dest = spatial_pixels(b,2,8,k444_chain_consumer,NULL,0x3800,true,discard,"partial-mip");
	chain_phase(20);''')
edit('return source && dest && preserved;','chain_phase(21);\n\treturn source && dest && preserved;')
start=source.index("static unsigned\nfiltered_chain(")
end=source.index("static unsigned\nfiltered_full_range(",start)
source=source[:start]+'''static int
chain_index(const char *mode)
{
	const char *prefix="--filtered-chain-";
	if (strncmp(mode,prefix,strlen(prefix))) return -1;
	const char *n=mode+strlen(prefix);
	return n[0]>='0' && n[0]<='7' && !n[1] ? n[0]-'0' : -1;
}

'''+source[end:]
edit('filtered_full_range(id<MTLDevice> dev, id<MTLLibrary> library)',
     'filtered_full_range(id<MTLDevice> dev, id<MTLLibrary> library, bool edge)')
edit('pipeline(dev,library,@"k442_blur_near",MTLPixelFormatRGBA16Float);\n\tid<MTLRenderPipelineState> linear = pipeline(dev,library,@"k442_blur_linear",MTLPixelFormatRGBA16Float);',
     'pipeline(dev,library,edge ? @"k444_edge_near" : @"k442_blur_near",MTLPixelFormatRGBA16Float);\n\tid<MTLRenderPipelineState> linear = pipeline(dev,library,edge ? @"k444_edge_linear" : @"k442_blur_linear",MTLPixelFormatRGBA16Float);')
edit('filtered_pixels(dst,0,16,values[i],values[i],false,false,"full-range")',
     'spatial_pixels(dst,0,16,(edge?edge_expected:zero_expected)[i],interior_expected[i],0,false,false,edge?"edge":"zero")')
edit('printf("K443 FULL RANGE mask=%x\\n",mask);\n\treturn mask;',
     '''id<MTLTexture> pattern = filtered_texture(dev,1,1,16);
	if (pattern) {
		uint16_t words[16*16*4];
		for (unsigned i=0;i<16*16;++i)
			for (unsigned c=0;c<4;++c) words[i*4+c]=k444_pattern_input[i];
		[pattern replaceRegion:MTLRegionMake2D(0,0,16,16) mipmapLevel:0 withBytes:words bytesPerRow:16*8];
		id<MTLCommandBuffer> cb=[q commandBuffer];
		if (filtered_draw(cb,near,dst,0,pattern,0,false,false) && completed(cb,"K444 boundary pattern") &&
		    spatial_pixels(dst,0,16,edge?k444_pattern_edge:k444_pattern_zero,interior_expected[1],0,false,false,"pattern"))
			mask|=16;
	}
	filtered_fill(dst,0,0,16,0x3a00);
	id<MTLCommandBuffer> interior_cb=[q commandBuffer];
	if (filtered_draw(interior_cb,near,dst,0,src,1,true,false) &&
	    completed(interior_cb,"K444 interior-only scissor") &&
	    spatial_pixels(dst,0,16,(edge?edge_expected:zero_expected)[1],interior_expected[1],0x3a00,true,false,"interior-only"))
		mask|=32;
	printf("K444 FULL RANGE edge=%u mask=%02x\\n",edge,mask);
	return mask;''')
edit('{ "k442_blur_linear", 1, k442_blur_linear_bc, sizeof(k442_blur_linear_bc) },',
     '{ "k442_blur_linear", 1, k442_blur_linear_bc, sizeof(k442_blur_linear_bc) },\n'
     '\t\t\t{ "k444_edge_near", 1, k444_edge_near_bc, sizeof(k444_edge_near_bc) },\n'
     '\t\t\t{ "k444_edge_linear", 1, k444_edge_linear_bc, sizeof(k444_edge_linear_bc) },')
edit('if (!strcmp(mode, "--filtered-full-range"))\n\t\t\treturn filtered_full_range(device,library) == 15 ? 0 : 1;',
     'if (!strcmp(mode, "--filtered-full-range") || !strcmp(mode, "--filtered-edge"))\n\t\t\treturn filtered_full_range(device,library,!strcmp(mode,"--filtered-edge")) == 63 ? 0 : 1;')
edit('if (!strcmp(mode, "--filtered-chain"))\n\t\t\treturn filtered_chain(device, library) == 0xff ? 0 : 1;',
     '''const int chain = chain_index(mode);
		if (chain >= 0) {
			for (uint32_t i=0;i<_dyld_image_count();++i) {
				const char *name=_dyld_get_image_name(i);
				const char *leaf=name?strrchr(name,'/'):NULL;
				if (name) printf("K444 LOADED IMAGE %p %s\\n",(const void *)_dyld_get_image_header(i),leaf?leaf+1:name);
			}
			bool ok;
			@autoreleasepool { ok=filtered_chain_case(device,library,!!(chain&4),!!(chain&2),!!(chain&1)); chain_phase(22); }
			chain_phase(23);
			return ok ? 0 : 1;
		}''')
edit('''"--mip-fetch", "--mip-fetch-repeat", "--mip-fetch-reverse", "--mip-chain",
		"--filtered-full-range", "--filtered-rebase", "--filtered-chain",
		"--lod-12", "--lod-13", "--lod-14", "--lod-15", "--lod-16",
		"--native-control", "--store-only", "--rt2-bgra", "--rt2-xr", NULL''',
     '''"--filtered-full-range", "--filtered-edge", "--filtered-rebase",
		"--filtered-chain-0", "--filtered-chain-1", "--filtered-chain-2", "--filtered-chain-3",
		"--filtered-chain-4", "--filtered-chain-5", "--filtered-chain-6", "--filtered-chain-7",
		"--mip-fetch", "--mip-chain", "--lod-16",
		"--native-control", "--store-only", "--rt2-bgra", "--rt2-xr", NULL''')
edit('K439R 31 K443 native 2D views table=7 plus first-use and CPU LOD trace','K439R 31 K444 spatial oracle and isolated chain cases')
edit('int failed = 0;\n\tunsigned left = 60;', 'int failed = 0;\n\tunsigned chain_mask = 0, chain_done = 0;\n\tunsigned left = 60;')
edit('8 + i, modes[i], error, got == pid, status, timed_out,', 'i == 17 ? 31 : 8 + i, modes[i], error, got == pid, status, timed_out,')
edit('8 + j, modes[j], (long long)now.tv_sec);','j == 17 ? 31 : 8 + j, modes[j], (long long)now.tv_sec);')
edit('if (error || got != pid) {','''const int chain = chain_index(modes[i]);
		if (chain >= 0) {
			chain_done |= 1u << chain;
			if (!error && got == pid && !timed_out && WIFEXITED(status) && WEXITSTATUS(status)==0)
				chain_mask |= 1u << chain;
			printf("K439R 30 chain outcomes done=%02x pass=%02x\\n",chain_done,chain_mask);
		}
		if (error || got != pid) {''')
edit('strcmp(argv[1], "--filtered-full-range") && strcmp(argv[1], "--mip-fetch-repeat")','strcmp(argv[1], "--filtered-full-range") && strcmp(argv[1], "--filtered-edge") && chain_index(argv[1]) < 0 && strcmp(argv[1], "--mip-fetch-repeat")')
# Existing signal handler is async-safe and already prints PC/LR; install for each chain.
edit('if (lod_case >= 0) {\n\t\tstruct sigaction sa = {0};','if (lod_case >= 0 || chain_index(argv[1]) >= 0) {\n\t\tstruct sigaction sa = {0};')
edit('lod_mark((unsigned)lod_case, 1, "suite-initialization-begin");',
     '''if (lod_case >= 0)
			lod_mark((unsigned)lod_case, 1, "suite-initialization-begin");
		else chain_phase(1);''')
edit('char line[160];\n\tchar *p = line;', 'char line[256];\n\tchar *p = line;')
edit('setenv("LAPIS_CONTENT_TEST", "1", 1);','''if (chain_index(argv[1]) >= 0) {
		for (uint32_t i=0;i<_dyld_image_count();++i) {
			const char *name=_dyld_get_image_name(i);
			const char *leaf=name?strrchr(name,'/'):NULL;
			if (name) printf("K444 IMAGE %p %s\\n",(const void *)_dyld_get_image_header(i),leaf?leaf+1:name);
		}
	}
	setenv("LAPIS_CONTENT_TEST", "1", 1);''')
(out/"lapis_content_test.m").write_text(source)

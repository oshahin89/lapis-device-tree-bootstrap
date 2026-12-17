from pathlib import Path
import sys
baseline,out=map(Path,sys.argv[1:])
here=Path(__file__).parent
s=(baseline/"lapis_content_test.m").read_text()
names=("lod_fetch0","lod_fetch1","lod_filtered_const","lod_filtered_nearest","lod_filtered_linear")
def sub(a,b):
 global s
 assert s.count(a)==1,a
 s=s.replace(a,b)
sub('#include "mip_read0_bc.h"', '#include "mip_read0_bc.h"\n'+'\n'.join(f'#include "{n}_bc.h"' for n in names))
sub('static int\nrun_suite(const char *mode)',(here/"lod-controls.inc").read_text()+'\nstatic int\nrun_suite(const char *mode)')
a='\t\t\t{ "mip_read0", 1, mip_read0_bc, sizeof(mip_read0_bc) },'
sub(a,a+'\n'+'\n'.join(f'\t\t\t{{ "{n}", 1, {n}_bc, sizeof({n}_bc) }},' for n in names))
sub('\t\tif (strcmp(mode, "--mip-fetch") == 0)','\t\tif (strcmp(mode, "--lod-controls") == 0)\n\t\t\treturn lod_controls(device, library) ? 0 : 1;\n\t\tif (strcmp(mode, "--mip-fetch") == 0)')
sub('"--mip-fetch", "--mip-chain", NULL','"--mip-fetch", "--mip-chain", "--lod-controls", NULL')
sub('strcmp(argv[1], "--mip-fetch") && strcmp(argv[1], "--mip-chain")))','strcmp(argv[1], "--mip-fetch") && strcmp(argv[1], "--mip-chain") && strcmp(argv[1], "--lod-controls")))')
(out/"lapis_content_test.m").write_text(s)

#!/usr/bin/env python3
"""Stage exact K449 adapter and the K450 standalone/passive/active diagnostics."""
from pathlib import Path
import shutil
import subprocess
import sys

out=Path(sys.argv[1])
mode=sys.argv[2]
gallium=Path(sys.argv[3])
here=Path(__file__).resolve().parent
base=Path({
    "isolated":"artifacts/.gpu-k449-allocator.J2L2bB",
    "passive":"artifacts/.gpu-k449-late.C0CHNF",
    "active":"artifacts/.gpu-k449-active.LIIKeM",
}[mode])
for name in ("HakiosMetalCA.m","lapis_hakios_metal.c","lapis_content_test.m","replay_data.h",
             "k448_private.h","lapis_test_air.h","r32-oracle.h","k444_spatial.h","build-staged.sh"):
    shutil.copyfile(base/name,out/name)
shutil.copyfile(gallium,out/"liblapis_gallium.dylib")
ca=(out/"HakiosMetalCA.m").read_text()

def edit(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)

ca=edit(ca,"- (instancetype)initWithAcceleratorPort:(io_service_t)port\n{",
         "- (instancetype)initWithAcceleratorPort:(io_service_t)port\n{\n    extern void lapis_k450_cache_graphics(void);\n    lapis_k450_cache_graphics();")
ca=edit(ca,"\tmissing = [[message substringFromIndex:NSMaxRange(at)] lastPathComponent];",
         '''    /* A reused per-application mirror is outside the strict native cache allowlist. */
    fprintf(stderr,"K439R 21 cache NOT_VERIFIED_COLD pipeline_mirror_fallback pid=%d\\n",getpid());
\tmissing = [[message substringFromIndex:NSMaxRange(at)] lastPathComponent];''')
(out/"HakiosMetalCA.m").write_text(ca)
if mode=="isolated":
    subprocess.run([sys.executable,str(here/"stage-isolated.py"),str(out)],check=True)
else:
    core=(out/"lapis_hakios_metal.c").read_text()
    # Live windows are anchored to the first selected live command after
    # actual GPU startup. Cold compilation must not exhaust absolute boot windows.
    old='''static unsigned k449_phase(uint64_t time)
{
    if(time<75000000||time>=225000000)return 5;
    return (unsigned)((time-75000000)/30000000);
}
static bool k449_trigger(uint64_t time,uint64_t touch,unsigned phase)
{
    if(phase>=5)return false;
    return phase==0 || (touch&&time>=touch&&time-touch<=1500000) ||
           time>=75000000+(uint64_t)(phase+1)*30000000-5000000;
}'''
    new='''static uint64_t k450_live_epoch;
static unsigned k449_phase(uint64_t time)
{
    if(!k450_live_epoch||time<k450_live_epoch||time-k450_live_epoch>=150000000)return 5;
    return (unsigned)((time-k450_live_epoch)/30000000);
}
static bool k449_trigger(uint64_t time,uint64_t touch,unsigned phase)
{
    if(phase>=5)return false;
    return phase==0 || (touch&&time>=touch&&time-touch<=1500000) ||
           time>=k450_live_epoch+(uint64_t)(phase+1)*30000000-5000000;
}'''
    core=edit(core,old,new)
    core=edit(core,"    unsigned phase=k449_phase(time);\n    if(phase>=5||k449_chosen[phase]||cb->num_ops<20)return 0;",
              '''    if(!k450_live_epoch&&time>=75000000&&cb->num_ops>=20){
        for(unsigned i=0;i<cb->num_ops;++i){
            const struct op *o=&cb->ops[i];
            const hakios_metal_texture *t=o->draw?o->draw->target:o->kind==OP_BLIT?o->tb:NULL;
            if(k448_xr(t)){k450_live_epoch=time;
                fprintf(stderr,"K450 EPOCH at=%llu\\n",(unsigned long long)time);break;}
        }
    }
    unsigned phase=k449_phase(time);
    if(phase>=5||k449_chosen[phase]||cb->num_ops<20)return 0;''')
    # Preserve writer tracking up to the relative window, with an explicit
    # upper bound in case cold startup never produces a matching command.
    core=core.replace("time>=225000000","time>=600000000").replace("cb->target_commit_us>=225000000","cb->target_commit_us>=600000000")
    assert "225000000" not in core
    (out/"lapis_hakios_metal.c").write_text(core)

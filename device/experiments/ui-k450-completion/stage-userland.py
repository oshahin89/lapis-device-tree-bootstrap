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
    uint64_t epoch=__atomic_load_n(&k450_live_epoch,__ATOMIC_ACQUIRE);
    if(!epoch||time<epoch||time-epoch>=180000000)return 6;
    return (unsigned)((time-epoch)/30000000);
}
static bool k449_trigger(uint64_t time,uint64_t touch,unsigned phase)
{
    if(phase>=5)return false;
    return phase==0 || (touch&&time>=touch&&time-touch<=1500000) ||
           time>=__atomic_load_n(&k450_live_epoch,__ATOMIC_ACQUIRE)+(uint64_t)(phase+1)*30000000-5000000;
}'''
    core=edit(core,old,new)
    core=edit(core,"    unsigned phase=k449_phase(time);\n    if(phase>=5||k449_chosen[phase]||cb->num_ops<20)return 0;",
              '''    if(!__atomic_load_n(&k450_live_epoch,__ATOMIC_ACQUIRE)&&cb->num_ops>=20){
        for(unsigned i=0;i<cb->num_ops;++i){
            const struct op *o=&cb->ops[i];
            const hakios_metal_texture *t=o->draw?o->draw->target:o->kind==OP_BLIT?o->tb:NULL;
            if(k448_xr(t)){__atomic_store_n(&k450_live_epoch,time,__ATOMIC_RELEASE);
                fprintf(stderr,"K450 EPOCH at=%llu\\n",(unsigned long long)time);break;}
        }
    }
    unsigned phase=k449_phase(time);
    if(phase>=5||k449_chosen[phase]||cb->num_ops<20)return 0;''')
    core=core.replace("static bool k449_chosen[5]","static bool k449_chosen[6]")
    core=core.replace("static unsigned k449_selected_phase=5","static unsigned k449_selected_phase=6")
    core=core.replace("phase>=5","phase>=6").replace("phase<5","phase<6")
    core=core.replace("static unsigned inputs[5],outputs[5]","static unsigned inputs[6],outputs[6]")
    core=edit(core,"static uint64_t k450_live_epoch;",(here/"live-phase.h").read_text()+"\nstatic uint64_t k450_live_epoch;")
    core=edit(core,"        unsigned slot=8+phase*2+(sid==1?0:1);",
              """        k450_phase_observe(phase,sid,cb->target_commit_us,w.generation,cb->xr_generation,generation,tag);
        unsigned slot=(phase==5?6:8+phase*2)+(sid==1?0:1);""")
    core=edit(core,"        k449_chosen[phase]=true;k449_selected_phase=phase;k449_focus_count=0;",
              "        k449_chosen[phase]=true;k449_selected_phase=phase;k449_focus_count=0;k450_brightness(time,phase);")
    # Preserve writer tracking up to the relative window, with an explicit
    # upper bound in case cold startup never produces a matching command.
    core=core.replace("time>=225000000","time>=600000000").replace("cb->target_commit_us>=225000000","cb->target_commit_us>=600000000")
    assert "225000000" not in core
    if mode=="active":
        # Insert before selector, after its resource helpers and mark array.
        anchor="static unsigned k448_choose(const hakios_metal_cb *cb,uint64_t time)"
        core=edit(core,anchor,(here/"live-active.h").read_text()+"\n"+anchor)
        core=edit(core,"    if(!k449_trigger(time,k449_touch_at,phase))return 0;",
                  """    if(!k449_trigger(time,k449_touch_at,phase))return 0;
    struct k450_chain candidate;
    if(phase>0&&!k450_chain_done&&!k450_find_chain(cb,&candidate)&&
       time<__atomic_load_n(&k450_live_epoch,__ATOMIC_ACQUIRE)+(uint64_t)(phase+1)*30000000-5000000)return 0;""")
        anchor="    fprintf(stderr,\"K448 EARLY c=%llu sid=%u ops=%u direct=%u first=%u last=%u omitted=%u"
        # Insert before this exact trace, after existing dependency selection.
        i=core.index(anchor)
        core=core[:i]+"    k450_prepare_chain(cb,k449_selected_phase);\n"+core[i:]
        core=edit(core,"    if(focus&&k449_focus_count<5){++k449_focus_count;lapis_k446_focus(content_commit,index);}",
                  "    if(k450_native_focus(index))lapis_k446_focus(content_commit,index);")
        core=edit(core,"        if(focus)k448_snapshot(d->target,d->levels[0],index,\"late-target-before\",true,d);\n        for(unsigned i=31,seen=0;focus&&i<62&&seen<2;++i)if(d->texs[i]&&(d->texs[i]->format==115||d->texs[i]->format==552)&&d->texs[i]->width>=128&&d->texs[i]->height>=64){\n            k445_texture(d->texs[i],index,\"active-input-slot\",i-31,0);\n            k448_snapshot(d->texs[i],0,index,\"early-input\",true,NULL);++seen;\n        }",
                  "        k450_active_before(d,index);")
        core=edit(core,"        if(store&&(clear||mask)&&(strstr(name,\"+TimgA2Xhfcu_Isrc(\")||strstr(name,\"+TimgA2Xhfcu_IsrcCcl(\")||strstr(name,\"glass_background\")))k448_snapshot(t,level,index,\"late-output\",false,d);",
                  "        k450_active_after(d,index,mask,store);")
        # The targeted snapshot replaces the old shared generic-budget function.
        begin=core.index("#ifdef K448_ACTIVE\n/* Deliberately intrusive GPU transfer")
        end=core.index("\nstatic void k448_before",begin)
        core=core[:begin]+core[end:]
        core=edit(core,"    bool focus=strstr(name,\"+TimgA2Xhfcu_Isrc(\")||strstr(name,\"+TimgA2Xhfcu_IsrcCcl(\")||strstr(name,\"glass_background\");\n","")
        build=(out/"build-staged.sh").read_text()
        build=edit(build,'"$GALLIUM" $M2V_LEFT','"$GALLIUM" $M2V_LEFT -lz')
        (out/"build-staged.sh").write_text(build)
    (out/"lapis_hakios_metal.c").write_text(core)

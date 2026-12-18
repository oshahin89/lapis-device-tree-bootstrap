#!/usr/bin/env python3
from pathlib import Path
import shutil,sys
out=Path(sys.argv[1]); mode=sys.argv[2]; here=Path(__file__).parent
base=Path('artifacts/.gpu-k448-nonfinite.ArHXxo')
for name in ['HakiosMetalCA.m','replay_data.h','k448_private.h','lapis_test_air.h','r32-oracle.h','k444_spatial.h','liblapis_gallium.dylib','build-staged.sh']:
    shutil.copyfile(base/name,out/name)
core=(base/'lapis_hakios_metal.c').read_text(); fixture=(base/'lapis_content_test.m').read_text()
def edit(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)
if mode=='allocator':
    # Failed setup cases first, then exact failing/finite/constant comparisons,
    # an independent order of repeated spatial and uniform exceptional inputs.
    fixture=edit(fixture,'{ORIGINAL,-1,0,0,0,1}, // separate four draw calls in one pass','''{ORIGINAL,-1,0,0,0,1}, // separate four draw calls in one pass
    {ORIGINAL,-1,0,0,0,0}, // repeated spatial after other workloads
    {ORIGINAL,4,0,0,0,0}, // repeated uniform -Inf
    {ORIGINAL,3,0,0,0,1}, // finite split
    {CONSTANT,3,0,0,0,0}, // finite-input constant''')
    anchor='static unsigned input_band('
    fixture=edit(fixture,anchor,'''static const unsigned k449_order[]={16,17,18,1,6,5,14,0,8,13,15,19,20,21,22,2,9,4,7};
static unsigned k449_slot(unsigned variant){for(unsigned i=0;i<sizeof(k449_order)/sizeof(k449_order[0]);++i)if(k449_order[i]==variant)return 8+i;return 8;}
'''+anchor)
    fixture=fixture.replace('8+variant,variant','k449_slot(variant),variant')
    fixture=edit(fixture,'for(unsigned i=0;i<sizeof(scenarios)/sizeof(scenarios[0]);++i){','for(unsigned run=0;run<sizeof(k449_order)/sizeof(k449_order[0]);++run){\n        unsigned i=k449_order[run];')
    fixture=edit(fixture,'unsigned bit=1u<<i;done|=bit;','unsigned bit=1u<<run;done|=bit;')
    fixture=edit(fixture,'K448 EXIT case=%u spawn=%d wait=%u status=%d timeout=%u\\n",i,err','K449 EXIT run=%u case=%u spawn=%d wait=%u status=%d timeout=%u\\n",run,i,err')
    fixture=edit(fixture,'K448 nonfinite isolation plus passive early provenance','K449 allocator recycle and reordered isolated coverage controls')
    fixture=edit(fixture,'K448 spawn=','K449 spawn=');fixture=edit(fixture,'K448 done=','K449 done=')
else:
    fixture='#define K448_ACTIVE_ONLY 1\n'+fixture
    core=edit(core,'#include <sys/sysctl.h>','#include <sys/sysctl.h>\n#include <mach/mach_time.h>')
    fixture=edit(fixture,'K448 active early readback only','K449 late provenance '+mode+'; no auto fixtures')
    start=core.index('static unsigned k448_choose(');end=core.index('static bool k448_direct',start)
    core=core[:start]+(here/'late-selector.h').read_text()+'''
static unsigned k449_selected_phase=5;
static bool k449_chosen[5];
static uint64_t k449_touch_at;
static unsigned k449_focus_count;
static unsigned k448_choose(const hakios_metal_cb *cb,uint64_t time)
{
    static uint64_t last_poll,last_ticks;
    unsigned phase=k449_phase(time);
    if(phase>=5||k449_chosen[phase]||cb->num_ops<20)return 0;
    if(!last_poll||time-last_poll>=250000){
        uint64_t ticks=0;size_t len=sizeof(ticks);last_poll=time;
        int r=sysctlbyname("hw.backlight.lapis_touch_ticks",&ticks,&len,NULL,0);
        if(!r&&len==sizeof(ticks)&&ticks&&ticks!=last_ticks){
            last_ticks=ticks;
            mach_timebase_info_data_t tb={0};mach_timebase_info(&tb);
            uint64_t now_ticks=mach_absolute_time();
            uint64_t age=(tb.denom&&now_ticks>=ticks)?(uint64_t)((__uint128_t)(now_ticks-ticks)*tb.numer/tb.denom/1000):UINT64_MAX;
            k449_touch_at=age<=time?time-age:0;
            fprintf(stderr,"K449 TOUCH at=%llu ticks=%llu phase=%u observed_touch=%llu\\n",(unsigned long long)time,(unsigned long long)ticks,phase,(unsigned long long)k449_touch_at);
        }
    }
    if(!k449_trigger(time,k449_touch_at,phase))return 0;
    for(unsigned i=0;i<cb->num_ops;++i){
        const struct op *o=&cb->ops[i];const hakios_metal_texture *t=o->draw?o->draw->target:o->kind==OP_BLIT?o->tb:NULL;
        if(!k448_xr(t))continue;
        k449_chosen[phase]=true;k449_selected_phase=phase;k449_focus_count=0;
        fprintf(stderr,"K449 SELECT c=%llu phase=%u sid=%u touch_seen=%llu ops=%u\\n",(unsigned long long)time,phase,t->surface,(unsigned long long)k449_touch_at,cb->num_ops);
        return t->surface;
    }
    return 0;
}
'''+core[end:]
    core=edit(core,'if(time>=95000000)return false;','if(time>=225000000)return false;')
    core=edit(core,'cb->target_commit_us>=95000000)return;','cb->target_commit_us>=225000000)return;')
    core=edit(core,'time>=95000000 || !t','time>=225000000 || !t')
    # Late resource dependencies: keep bookends plus significant actual producer/consumer names.
    anchor='    unsigned dependencies=0;'
    core=edit(core,anchor,'''    unsigned focus=0;
    for(unsigned i=0;i<cb->num_ops&&i<256;++i){
        char name[128];k445_name(&cb->ops[i],name);
        if(focus<6&&(strstr(name,"+TimgA2Xhfcu_Isrc(")||strstr(name,"+TimgA2Xhfcu_IsrcCcl(")||strstr(name,"glass_background")||strstr(name,"variable_blur_downsample"))){
            if(!k448_mark[i]){k448_mark[i]=true;++focus;}
        }
    }
'''+anchor)
    # Every operation in the selected command has a compact candidate record. Detailed native
    # state/readback remains bounded; acceptance is logged separately after run_draw.
    core=edit(core,'    if(!k448_sid||index>=256||!k448_mark[index])return;\n    char name[128];k445_name(o,name);','''    if(!k448_sid)return;
    char name[128];k445_name(o,name);
    if(index<512){
        const struct draw *d=o->draw;const hakios_metal_texture *t=d?d->target:o->kind==OP_BLIT?o->tb:NULL;
        fprintf(stderr,"K449 PLAN c=%llu op=%u kind=%u sid=%u res=%p mip=%u layer=%u clear=%x load=%x store=%x shader=%s\\n",
            (unsigned long long)content_commit,index,o->kind,t?t->surface:0,k445_res(t),t?((d?d->levels[0]:o->kind==OP_BLIT?o->rect[5]:0)+t->k445_base_level):0,t?t->k445_base_layer:0,d?d->clear:0,d?d->dontcare_load:0,d?d->dontcare_store:0,name);
    } else if(index==512) fprintf(stderr,"K449 PLAN OMIT c=%llu from=512\\n",(unsigned long long)content_commit);
    if(index>=256||!k448_mark[index])return;
    bool focus=strstr(name,"+TimgA2Xhfcu_Isrc(")||strstr(name,"+TimgA2Xhfcu_IsrcCcl(")||strstr(name,"glass_background");
    if(focus&&k449_focus_count<5){++k449_focus_count;lapis_k446_focus(content_commit,index);}''')
    core=edit(core,'    if(selected&&t){','''    if(k448_sid&&index<512&&t)fprintf(stderr,"K449 EXEC c=%llu op=%u sid=%u mask=%x clear=%u store=%u submits=%u/%u\\n",(unsigned long long)cb->target_commit_us,index,t->surface,mask,clear,store,before,after);
    if(selected&&t){''')
    # Show if the writer is older/newer instead of calling every last candidate current.
    core=edit(core,'static void k448_last_writer(const hakios_metal_cb *cb,unsigned sid)','static void k448_last_writer(const hakios_metal_cb *cb,unsigned sid,uint32_t tag)')
    core=edit(core,'    if(w.sid)fprintf(stderr,"K448 LAST','''    unsigned phase=k449_phase(cb->target_commit_us);
    if(w.sid&&phase<5){
        unsigned slot=8+phase*2+(sid==1?0:1);
        fprintf(stderr,"K439R %02u p=%u s=%u c=%llu w=%llu o=%u g=%llu/%llu/%llu t=%08x\\n",slot,phase,sid,(unsigned long long)cb->target_commit_us,(unsigned long long)w.commit,w.op,(unsigned long long)w.generation,(unsigned long long)cb->xr_generation,(unsigned long long)generation,tag);
    }
    if(w.sid)fprintf(stderr,"K448 LAST''')
    core=edit(core,'k448_last_writer(cb,p->sid);','k448_last_writer(cb,p->sid,tag);')
    # Avoid spending active readback budget on 256x1 lookup tables or tiny transparent boot targets.
    core=edit(core,'static unsigned inputs[4],outputs[4];','static unsigned inputs[5],outputs[5];')
    core=edit(core,'unsigned phase=content_commit<72000000?0:content_commit<78000000?1:content_commit<85000000?2:3;','unsigned phase=k449_phase(content_commit);if(phase>=5)return;')
    core=edit(core,'if(w>4096)return;','if(w>4096||w<128||h<64)return;')
    core=edit(core,'if(*budget>=3)return;','if(*budget>=4)return;')
    core=edit(core,'for(unsigned i=31,seen=0;i<62&&seen<2;++i)if(d->texs[i]&&d->texs[i]->format==115){','''if(focus)k448_snapshot(d->target,d->levels[0],index,"late-target-before",true);
        for(unsigned i=31,seen=0;focus&&i<62&&seen<2;++i)if(d->texs[i]&&(d->texs[i]->format==115||d->texs[i]->format==552)&&d->texs[i]->width>=128&&d->texs[i]->height>=64){''')
    core=edit(core,'if(store&&(clear||mask))k448_snapshot(t,level,index,"early-output",false);','''char name[128];k445_name(o,name);
        if(store&&(clear||mask)&&(strstr(name,"+TimgA2Xhfcu_Isrc(")||strstr(name,"+TimgA2Xhfcu_IsrcCcl(")||strstr(name,"glass_background")))k448_snapshot(t,level,index,"late-output",false);''')
    if mode=='active':
        core=edit(core,'const char *role,bool input)\n{\n    static unsigned inputs[5]', 'const char *role,bool input,const struct draw *rect)\n{\n    static unsigned inputs[5]')
        core=edit(core,'if(w>4096||w<128||h<64)return;','''if(w>4096||w<128||h<64)return;
    unsigned x0=0,y0=0;
    if(rect&&rect->has_scissor){x0=rect->scissor[0];y0=rect->scissor[1];if(x0>=w||y0>=h)return;
        w=rect->scissor[2]<w-x0?rect->scissor[2]:w-x0;h=rect->scissor[3]<h-y0?rect->scissor[3]:h-y0;}
    if(!w||!h)return;''')
        core=edit(core,'level,0,y,w,rows,pixels,w*8);','level,x0,y+y0,w,rows,pixels,w*8);')
        core=edit(core,'unsigned count=0,nf=0,nfp=0,alpha_nf=0,zero=0,alpha0=0,errors=0,min=65535,max=0;','unsigned count=0,nf=0,nfp=0,alpha_nf=0,zero=0,alpha0=0,errors=0,min=65535,max=0;uint32_t tag=2166136261u;')
        core=edit(core,'const uint16_t *p=pixels+j*4;unsigned n=0;','const uint16_t *p=pixels+j*4;unsigned n=0;for(unsigned z=0;z<8;++z)tag=(tag^((const uint8_t*)p)[z])*16777619u;')
        core=edit(core,'role,x,y+rows/2,p[0]','role,x+x0,y+y0+rows/2,p[0]')
        core=edit(core,'    free(pixels);\n}\n#endif\n\nstatic void k448_before','    fprintf(stderr,"K449 PIX c=%llu op=%u role=%s region=%u,%u,%u,%u tag=%08x\\n",(unsigned long long)content_commit,op,role,x0,y0,w,h,tag);\n    free(pixels);\n}\n#endif\n\nstatic void k448_before')
        core=edit(core,'"late-target-before",true);','"late-target-before",true,d);')
        core=edit(core,'"early-input",true);','"early-input",true,NULL);')
        core=edit(core,'"late-output",false);','"late-output",false,d);')
        core='#define K448_ACTIVE 1\n'+edit(core,'k448_texture(d->texs[i],index,','k445_texture(d->texs[i],index,')
(out/'lapis_hakios_metal.c').write_text(core)
(out/'lapis_content_test.m').write_text(fixture)

from pathlib import Path
import sys
here=Path(__file__).resolve().parent
p=Path(sys.argv[1])/'lapis_hakios_metal.c'
s=p.read_text()
def edit(a,b):
    global s
    assert s.count(a)==1,a
    s=s.replace(a,b)
a='static bool k450_chain_op(unsigned index)'
edit(a,(here/'selector.h').read_text()+a)
edit('if(k450_chain_done||phase==0||phase>=6||!k450_find_chain(cb,&k450_chain))return;',r'''
    if(alt452==cb->target_commit_us&&alt452){
        k448_mark[base452]=k448_mark[mip452]=k448_mark[glass452]=true;
        follow452(cb,glass452);
        fprintf(stderr,"K439R 29 alt c=%llu base=%u mip=%u glass=%u slot=%u sid=%u\n",
          (unsigned long long)alt452,base452,mip452,glass452,slot452-31,cb->ops[glass452].draw->target->surface);
        return;
    }
    if(k450_chain_done||phase>=6||!k450_find_chain(cb,&k450_chain))return;
    ++stat452.exact; report452("pair");''')
a='    if(phase>=6||k449_chosen[phase]||cb->num_ops<20)return 0;'
edit(a,r'''
    static bool armed452;if(!armed452){armed452=true;report452("armed");}
    if(phase>=6||stat452.scanned>=4096||(alt452&&k450_chain_done))return 0;
    unsigned trial=++stat452.scanned,sid452=0;
    if(cb->num_ops<5)++stat452.short_cb;
    if(cb->num_ops>256)++stat452.truncated;
    for(unsigned i=0;i<cb->num_ops&&i<256;i++){
        const struct op *o=&cb->ops[i];
        if(o->draw&&k448_xr(o->draw->target))sid452=o->draw->target->surface;
        if(k450_isrc(o,true))++stat452.ccl;
    }
    if(!sid452)++stat452.no_xr;
    else if(cb->num_ops>=5){
        struct k450_chain found;
        bool pair=!k450_chain_done&&k450_find_chain(cb,&found);
        bool alt=!pair&&!alt452&&cb->target_commit_us&&find452(cb);
        if(pair||alt){
            if(alt){alt452=cb->target_commit_us;stat452.alternate++;sid452=cb->ops[glass452].draw->target->surface;}
            k449_selected_phase=phase;k449_focus_count=0;k450_brightness(time,phase);
            report452(alt?"clamp":"match");
            fprintf(stderr,"K452 SELECT c=%llu phase=%u sid=%u alt=%u ops=%u\n",(unsigned long long)cb->target_commit_us,phase,sid452,alt,cb->num_ops);
            return sid452;
        }
        ++stat452.no_edge;
    }
    if(!(trial&(trial-1)))report452("scan");
    return 0;''')
start=s.index('    if(!last_poll||',s.index('static unsigned k448_choose('))
end=s.index('\n}',start)
s=s[:start]+s[end:]
edit('if(k450_native_focus(index))lapis_k446_focus','if(k450_native_focus(index)||selected452(index))lapis_k446_focus')
a='        k450_active_before(d,index);'
edit(a,r'''
        if(selected452(index)){
            const hakios_metal_texture *dst=d->target;
            fprintf(stderr,"K452 BEGIN op=%u level=%u format=%u\n",index,d->levels[0],dst->format);
            for(unsigned k=31,n=0;k<62&&n<3;k++){
                const hakios_metal_texture *t=d->texs[k];
                if(!t||!t->t||t->bpp!=8||t->width<2||t->height<2)continue;
                uint16_t v[16]={0};unsigned x=t->width/2-1,y=t->height/2-1;
                int rc=lapis_gpu_tex_read_level(t->device->gpu,t->t,0,x,y,2,2,v,16);
                fprintf(stderr,"K452 WINDOW op=%u slot=%u xy=%u/%u rc=%d level=%u layer=%u a=%04x/%04x/%04x/%04x\n",
                    index,k-31,x,y,rc,t->k445_base_level,t->k445_base_layer,v[3],v[7],v[11],v[15]);
                ++n;
            }
            if(index==glass452)k450_full(dst,d->levels[0],index,"alt-glass-before",4,d);
            lapis_k446_focus(content_commit,index);
            lapis_k451_probe(dst->device->gpu,dst->t,1,0,NULL);
        }
'''+a)
a='        k450_active_after(d,index,mask,store);'
edit(a,r'''
        if(selected452(index)){
            lapis_k446_focus(content_commit,index);
            if(mask&&store){
                k450_full(t,level,index,index==base452?"alt-base":index==mip452?"alt-mip":"alt-glass-after",
                   index==glass452?4:0,index==glass452?d:NULL);
            }
            lapis_k446_focus(0,0);
            uint16_t v[4]={0};
            int rc=level?-5:lapis_k451_probe(t->device->gpu,t->t,0,0,v);
            fprintf(stderr,"K452 END op=%u mask=%x store=%u direct=%d origin=%04x/%04x/%04x/%04x sid=%u\n",
                index,mask,store,rc,v[0],v[1],v[2],v[3],t->surface);
        }
'''+a+r'''
        if(selected452(index)||k450_chain_op(index)){
            stat452.complete++;
            report452(mask&&store?"observed":"skipped");
        }''')
edit('static const unsigned limits[]={4,1,5,6,2};','static const unsigned limits[]={6,1,5,6,4};')
edit('512*1024,384*1024,128*1024,512*1024,512*1024','128*1024,96*1024,64*1024,96*1024,128*1024')
p.write_text(s)

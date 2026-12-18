/* Bounded early XR provenance. Ledger entries are accepted potential writers,
 * not proof of coverage or tile writeback. All ledger updates under submit_lock. */
struct k448_writer {
    unsigned sid,op,kind,mip,layer,mask,clear,store;
    uint64_t commit,generation;
    const void *resource;
   unsigned before,after;
};
static struct k448_writer k448_ledger[8];
static _Thread_local bool k448_mark[256];
static _Thread_local unsigned k448_sid;

static bool k448_xr(const hakios_metal_texture *t)
{
    return t && t->surface && (t->format==552||t->format==553) &&
           t->width==1242 && t->height==2688;
}
static unsigned k448_choose(const hakios_metal_cb *cb,uint64_t time)
{
    static struct {unsigned sid,used[4];} targets[3];
    const unsigned phase=time<72000000?0:time<78000000?1:time<85000000?2:3;
    for(unsigned i=0;i<cb->num_ops;++i){
        const struct op *o=&cb->ops[i];
        const hakios_metal_texture *t=o->draw?o->draw->target:o->kind==OP_BLIT?o->tb:NULL;
        if(!k448_xr(t))continue;
        for(unsigned j=0;j<3;++j) {
            if(targets[j].sid && targets[j].sid!=t->surface)continue;
            if(!targets[j].sid)targets[j].sid=t->surface;
            if(targets[j].used[phase]>=(phase==0?2:1))return 0;
            targets[j].used[phase]++;
            return t->surface;
        }
    }
    return 0;
}
static bool k448_direct(const struct op *o,unsigned sid)
{
    if(o->kind==OP_BLIT)return o->tb&&o->tb->surface==sid;
    return o->draw&&o->draw->target&&o->draw->target->surface==sid;
}
static void k448_plan(const hakios_metal_cb *cb,unsigned sid)
{
    memset(k448_mark,0,sizeof(k448_mark));k448_sid=sid;
    unsigned direct[256],n=0,omitted=0;
    for(unsigned i=0;i<cb->num_ops;++i)if(k448_direct(&cb->ops[i],sid)){
        if(i<256)direct[n++]=i;else ++omitted;
    }
    for(unsigned j=0;j<n;++j){
        if(j<4||j+4>=n)k448_mark[direct[j]]=true;else ++omitted;
    }
    unsigned dependencies=0;
    for(unsigned j=cb->num_ops<256?cb->num_ops:256;j>0&&dependencies<8;--j){
        if(!k448_mark[j-1])continue;
        for(unsigned p=j-1;p>0&&dependencies<8;--p){
            const struct op *o=&cb->ops[p-1];bool edge=false;
            if(o->draw)for(unsigned a=0;a<8;++a){
                const hakios_metal_texture *t=a?o->draw->more[a-1]:o->draw->target;
                if(k445_reads(&cb->ops[j-1],k445_res(t)))edge=true;
            }else if(o->kind==OP_BLIT)edge=k445_reads(&cb->ops[j-1],k445_res(o->tb));
            else if(o->kind==OP_MIPMAPS)edge=k445_reads(&cb->ops[j-1],k445_res(o->ta));
            if(edge&&!k448_mark[p-1]){
                ++dependencies;k448_mark[p-1]=true;
                fprintf(stderr,"K448 DEP c=%llu writer=%u consumer=%u resource-candidate\n",(unsigned long long)content_commit,p-1,j-1);
            }
        }
    }
    fprintf(stderr,"K448 EARLY c=%llu sid=%u ops=%u direct=%u first=%u last=%u omitted=%u deps=%u\n",
        (unsigned long long)content_commit,sid,cb->num_ops,n,n?direct[0]:UINT_MAX,n?direct[n-1]:UINT_MAX,omitted,dependencies);
}
extern unsigned lapis_k448_rt_mask(struct lapis_gpu_render *,unsigned);

#ifdef K448_ACTIVE
/* Deliberately intrusive GPU transfer, only in the separately labeled active image. */
static void k448_snapshot(const hakios_metal_texture *t,unsigned level,unsigned op,const char *role,bool input)
{
    static unsigned inputs[4],outputs[4];
    if(!t||!t->t||level>=t->levels||t->bpp!=8||(t->format!=115&&t->format!=552&&t->format!=553))return;
    unsigned phase=content_commit<72000000?0:content_commit<78000000?1:content_commit<85000000?2:3;
    unsigned *budget=input?&inputs[phase]:&outputs[phase];
    if(*budget>=3)return;
    unsigned w=t->width>>level,h=t->height>>level;if(!w)w=1;if(!h)h=1;
    if(w>4096)return;
    bool full=(uint64_t)w*h<=65536;
    unsigned passes=full?1:(h<7?h:7),rows=full?h:1;
    uint16_t *pixels=malloc((size_t)w*rows*8);if(!pixels)return;
    ++*budget;
    unsigned count=0,nf=0,nfp=0,alpha_nf=0,zero=0,alpha0=0,errors=0,min=65535,max=0;
    for(unsigned i=0;i<passes;++i){
        unsigned y=full||passes==1?0:(uint64_t)(h-1)*i/(passes-1);
        int rc=lapis_gpu_tex_read_level(t->device->gpu,t->t,level,0,y,w,rows,pixels,w*8);
        if(rc){++errors;continue;}
        for(unsigned j=0;j<w*rows;++j){
            const uint16_t *p=pixels+j*4;unsigned n=0;
            for(unsigned k=0;k<4;++k){
                if(t->format==115&&(p[k]&0x7c00)==0x7c00){++n;++nf;if(k==3)++alpha_nf;}
                if(k<3){if(p[k]<min)min=p[k];if(p[k]>max)max=p[k];}
            }
            nfp+=n!=0;++count;
            unsigned mask=t->format==115?0x7fff:0xffff;
            zero+=((p[0]|p[1]|p[2])&mask)==0;alpha0+=(p[3]&mask)==0;
        }
        for(unsigned k=0;k<3;++k){
            unsigned x=(uint64_t)(w-1)*k/2;const uint16_t *p=pixels+((size_t)(rows/2)*w+x)*4;
            fprintf(stderr,"K448 PX c=%llu op=%u role=%s xy=%u,%u raw=%04x/%04x/%04x/%04x\n",
                (unsigned long long)content_commit,op,role,x,y+rows/2,p[0],p[1],p[2],p[3]);
        }
    }
    k445_texture(t,op,role,0,level);
    fprintf(stderr,"K448 ACTIVE c=%llu op=%u role=%s fmt=%u mip=%u base_layer=%u full=%u extent=%ux%u n=%u nf_lanes=%u nf_pixels=%u nf_alpha=%u zero_rgb=%u alpha0=%u raw_min=%u raw_max=%u errors=%u\n",
         (unsigned long long)content_commit,op,role,t->format,level,t->k445_base_layer,full,w,h,count,nf,nfp,alpha_nf,zero,alpha0,min,max,errors);
    free(pixels);
}
#endif

static void k448_before(const struct op *o,unsigned index)
{
    if(!k448_sid||index>=256||!k448_mark[index])return;
    char name[128];k445_name(o,name);
    fprintf(stderr,"K448 OP c=%llu op=%u kind=%u shader=%s direct=%u\n",
        (unsigned long long)content_commit,index,o->kind,name,k448_direct(o,k448_sid));
    if(o->draw){
        const struct draw *d=o->draw;
        fprintf(stderr,"K448 STATE c=%llu op=%u clear=%x load_dc=%x store_dc=%x color=%g/%g/%g/%g vertices=%u scissor=%u,%u,%u,%u viewport=%g,%g,%g,%g\n",
           (unsigned long long)content_commit,index,d->clear,d->dontcare_load,d->dontcare_store,
           d->clear_color[0],d->clear_color[1],d->clear_color[2],d->clear_color[3],d->args.count,
           d->scissor[0],d->scissor[1],d->scissor[2],d->scissor[3],
           d->viewport[0],d->viewport[1],d->viewport[2],d->viewport[3]);
        for(unsigned a=0;a<8;++a) {
            const hakios_metal_texture *t=a?d->more[a-1]:d->target;
            if(t)k445_texture(t,index,"early-rt",a,d->levels[a]);
        }
        unsigned seen=0;
        for(unsigned i=31;i<62;++i)if(d->texs[i]){
            if(seen++<6)k445_texture(d->texs[i],index,"early-fs",i-31,0);
        }
        if(seen>6)fprintf(stderr,"K448 OMIT c=%llu op=%u inputs=%u\n",(unsigned long long)content_commit,index,seen-6);
#ifdef K448_ACTIVE
        // Inspect FP16 source views first, prior to draw; base level only.
        for(unsigned i=31,seen=0;i<62&&seen<2;++i)if(d->texs[i]&&d->texs[i]->format==115){
            k445_texture(d->texs[i],index,"active-input-slot",i-31,0);
            k448_snapshot(d->texs[i],0,index,"early-input",true);++seen;
        }
#endif
    } else if(o->kind==OP_BLIT){
        k445_texture(o->ta,index,"early-copy-source",0,o->rect[0]);
        k445_texture(o->tb,index,"early-copy-dest",0,o->rect[5]);
        fprintf(stderr,"K448 COPY c=%llu op=%u src=%u,%u,%u,%u dst=%u,%u\n",(unsigned long long)content_commit,index,
            o->rect[1],o->rect[2],o->rect[3],o->rect[4],o->rect[6],o->rect[7]);
    }else if(o->kind==OP_MIPMAPS)k445_texture(o->ta,index,"early-mipmap",0,0);
}

static void k448_after(hakios_metal_cb *cb,const struct op *o,unsigned index,unsigned before)
{
    if(handoff_role!='B'||cb->failed||cb->target_commit_us>=95000000)return;
    const struct draw *d=o->draw;
    const hakios_metal_texture *t=d?d->target:o->kind==OP_BLIT?o->tb:NULL;
    unsigned clear=d?!!(d->clear&1):0,store=d?!(d->dontcare_store&1):1;
    unsigned mask=d&&o->kind==OP_DRAW?lapis_k448_rt_mask(d->render,0):o->kind==OP_BLIT?15:0;
    unsigned level=d?d->levels[0]:o->kind==OP_BLIT?o->rect[5]:0;
    const bool selected=k448_sid&&index<256&&k448_mark[index];
    unsigned after=lapis_gpu_submits();
    if(selected&&t){
        fprintf(stderr,"K448 ACCEPT c=%llu op=%u sid=%u mask=%x clear=%u store=%u submits=%u/%u\n",
            (unsigned long long)cb->target_commit_us,index,t->surface,mask,clear,store,before,after);
        k445_texture(t,index,"early-after",0,level);
#ifdef K448_ACTIVE
        if(store&&(clear||mask))k448_snapshot(t,level,index,"early-output",false);
#endif
    }
    if(!k448_xr(t)||!store||(!clear&&!mask))return;
    for(unsigned j=0;j<8;++j)if(!k448_ledger[j].sid||k448_ledger[j].sid==t->surface){
        k448_ledger[j]=(struct k448_writer){t->surface,index,o->kind,level+t->k445_base_level,t->k445_base_layer,mask,clear,store,
            cb->target_commit_us,cb->xr_generation,k445_res(t),before,after};
        break;
    }
}
static void k448_last_writer(const hakios_metal_cb *cb,unsigned sid)
{
    if(pthread_mutex_trylock(&submit_lock)!=0)return;
    struct k448_writer w={0};
    for(unsigned j=0;j<8;++j)if(k448_ledger[j].sid==sid){w=k448_ledger[j];break;}
    uint64_t generation=submit_generation;
    pthread_mutex_unlock(&submit_lock);
    if(w.sid)fprintf(stderr,"K448 LAST sample=%llu sid=%u writer=%llu op=%u kind=%u res=%p mip=%u layer=%u mask=%x clear=%u store=%u subs=%u/%u writer_gen=%llu sample_gen=%llu newest_gen=%llu\n",
        (unsigned long long)cb->target_commit_us,sid,(unsigned long long)w.commit,w.op,w.kind,w.resource,w.mip,w.layer,w.mask,w.clear,w.store,
        w.before,w.after,(unsigned long long)w.generation,(unsigned long long)cb->xr_generation,(unsigned long long)generation);
}

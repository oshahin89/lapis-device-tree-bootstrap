/* K450 intrusive readback only. Select a genuine Isrc -> small FP16 -> Ccl
 * resource edge, then mip producers and a matching glass consumer.
 * Never select by a historical command number. */
#include <zlib.h>
#include <math.h>
struct k450_chain {
    uint64_t command;
    unsigned major,small[2],ccl,mips[5],nmips,glass,glass_slot;
};
static struct k450_chain k450_chain;
static bool k450_chain_done;
static unsigned k450_active_bits,k450_active_errors;
static size_t k450_dump_used[5];
static unsigned k450_dump_count[5];
static bool k450_isrc(const struct op *o,bool clamped)
{
    if(!o->draw)return false;
    char name[128];k445_name(o,name);
    return strstr(name,"VfxU10Xh(")&&strstr(name,clamped?"+TimgA2Xhfcu_IsrcCcl(":"+TimgA2Xhfcu_Isrc(");
}
static bool k450_same_level(const hakios_metal_texture *dst,unsigned level,const hakios_metal_texture *src)
{
    return dst&&src&&k445_res(dst)==k445_res(src)&&
           dst->k445_base_level+level==src->k445_base_level&&dst->k445_base_layer==src->k445_base_layer;
}
static bool k450_find_chain(const hakios_metal_cb *cb,struct k450_chain *result)
{
    unsigned limit=cb->num_ops<256?cb->num_ops:256;
    for(unsigned i=0;i<limit;i++){
        const struct op *o=&cb->ops[i];
        if(!k450_isrc(o,true))continue;
        const struct draw *d=o->draw;
        const hakios_metal_texture *src=d->texs[34],*dst=d->target;
        if(!src||!dst||src->format!=115||dst->format!=115||src->levels!=1||
           (uint64_t)src->width*src->height>65536||dst->levels<2||d->levels[0]!=0)continue;
        struct k450_chain c={.command=cb->target_commit_us,.major=UINT_MAX,.small={UINT_MAX,UINT_MAX},
                            .ccl=i,.glass=UINT_MAX,.glass_slot=UINT_MAX};
        unsigned count=0;
        for(unsigned j=i;j>0&&i-j<48;--j){
            const struct op *p=&cb->ops[j-1];
            if(k450_isrc(p,false)&&k450_same_level(p->draw->target,p->draw->levels[0],src)){
                const hakios_metal_texture *xr=p->draw->texs[34];
                if(!xr||(xr->format!=552&&xr->format!=553))break;
                if(count==2)break;
                c.small[1-count++]=j-1;
            }
        }
        if(count!=2)continue;
        bool intervening=false;
        for(unsigned j=c.small[0];j<i&&!intervening;j++){
            if(j==c.small[0]||j==c.small[1])continue;
            const struct op *p=&cb->ops[j];
            if(p->draw)for(unsigned a=0;a<8;a++){
                const hakios_metal_texture *target=a?p->draw->more[a-1]:p->draw->target;
                if(k450_same_level(target,p->draw->levels[a],src))intervening=true;
            }
            else if(p->kind==OP_BLIT&&k450_same_level(p->tb,p->rect[5],src))intervening=true;
            else if(p->kind==OP_MIPMAPS&&p->ta&&k445_res(p->ta)==k445_res(src))intervening=true;
        }
        if(intervening)continue;
        const hakios_metal_texture *small_xr=cb->ops[c.small[0]].draw->texs[34];
        /* The large Isrc producer is an independent witness, not assumed to
         * feed the small Ccl branch. */
        for(unsigned j=c.small[0];j>0;--j){
            const struct op *p=&cb->ops[j-1];
            if(!k450_isrc(p,false)||p->draw->args.count!=6)continue;
            const hakios_metal_texture *xr=p->draw->texs[34],*t=p->draw->target;
            if(xr&&t&&small_xr&&k445_res(xr)==k445_res(small_xr)&&(xr->format==552||xr->format==553)&&t->format==115&&
               (uint64_t)t->width*t->height>65536){c.major=j-1;break;}
        }
        for(unsigned j=i+1;j<limit;j++){
            const struct op *p=&cb->ops[j];
            if(!p->draw)continue;
            const struct draw *w=p->draw;
            char name[128];k445_name(p,name);
            if(strstr(name,"variable_blur_downsample")&&k445_res(w->target)==k445_res(dst)&&
               w->levels[0]>0&&c.nmips<5)c.mips[c.nmips++]=j;
            if(strstr(name,"glass_background")){
                for(unsigned slot=31;slot<62;slot++)if(w->texs[slot]&&k445_res(w->texs[slot])==k445_res(dst)){
                    c.glass=j;c.glass_slot=slot;break;
                }
                if(c.glass!=UINT_MAX)break;
            }
        }
        if(!c.nmips||c.glass==UINT_MAX)continue;
        *result=c;return true;
    }
    return false;
}
static bool k450_chain_op(unsigned index)
{
    if(!k450_chain_done||content_commit!=k450_chain.command)return false;
    if(index==k450_chain.major||index==k450_chain.small[0]||index==k450_chain.small[1]||
       index==k450_chain.ccl||index==k450_chain.glass)return true;
    for(unsigned i=0;i<k450_chain.nmips;i++)if(index==k450_chain.mips[i])return true;
    return false;
}
static bool k450_native_focus(unsigned index)
{
    return k450_chain_op(index);
}
static void k450_prepare_chain(const hakios_metal_cb *cb,unsigned phase)
{
    if(k450_chain_done||phase==0||phase>=6||!k450_find_chain(cb,&k450_chain))return;
    k450_chain_done=true;
    fprintf(stderr,"K450 CHAIN c=%llu major=%u small=%u,%u ccl=%u mips=%u glass=%u slot=%u\n",
            (unsigned long long)k450_chain.command,k450_chain.major,k450_chain.small[0],
            k450_chain.small[1],k450_chain.ccl,k450_chain.nmips,k450_chain.glass,k450_chain.glass_slot-31);
    fprintf(stderr,"K439R 29 chain c=%llu major=%u small=%u/%u ccl=%u mipn=%u glass=%u\n",
            (unsigned long long)k450_chain.command,k450_chain.major,k450_chain.small[0],
            k450_chain.small[1],k450_chain.ccl,k450_chain.nmips,k450_chain.glass);
    for(unsigned i=0;i<256;i++)if(k450_chain_op(i))k448_mark[i]=true;
}
static uint32_t k450_tag(const void *bytes,size_t size)
{
    const uint8_t *p=bytes;uint32_t t=2166136261u;
    for(size_t i=0;i<size;i++)t=(t^p[i])*16777619u;
    return t;
}
/* Disjoint budgets: small input/outputs, Ccl, mip writes, glass input,
 * glass target. A full 64x192 image uses 98304 raw bytes; compression
 * is lossless. Over-budget image records are declared unavailable. */
static void k450_full(const hakios_metal_texture *t,unsigned level,unsigned op,const char *role,
                       unsigned bucket,const struct draw *rect)
{
    static const unsigned limits[]={4,1,5,6,2};
    static const size_t budget[]={512*1024,384*1024,128*1024,512*1024,512*1024};
    if(bucket>=5||!t||!t->t||level>=t->levels||t->bpp!=8||
       (t->format!=115&&t->format!=552&&t->format!=553))return;
    if(k450_dump_count[bucket]>=limits[bucket]){
        fprintf(stderr,"K450 DATA OMIT op=%u role=%s bucket=%u count\n",op,role,bucket);return;
    }
    ++k450_dump_count[bucket];
    unsigned w=t->width>>level,h=t->height>>level;if(!w)w=1;if(!h)h=1;
    unsigned x=0,y=0;
    if(rect&&rect->has_scissor){
        x=rect->scissor[0];y=rect->scissor[1];if(x>=w||y>=h)return;
        if(rect->scissor[2]<w-x)w=rect->scissor[2];else w-=x;
        if(rect->scissor[3]<h-y)h=rect->scissor[3];else h-=y;
    }
    if(!w||!h||w>4096){fprintf(stderr,"K450 DATA OMIT op=%u role=%s invalid-region\n",op,role);++k450_active_errors;return;}
    unsigned full=(uint64_t)w*h<=65536,rows=full?h:7;
    size_t size=(size_t)w*rows*8;
    uint16_t *pixels=malloc(size);
    if(!pixels){++k450_active_errors;return;}
    int rc=0;uint32_t before=lapis_gpu_submits();uint64_t start=now_ns();
    if(full)rc=lapis_gpu_tex_read_level(t->device->gpu,t->t,level,x,y,w,h,pixels,w*8);
    else for(unsigned j=0;j<rows&&!rc;j++)
        rc=lapis_gpu_tex_read_level(t->device->gpu,t->t,level,x,y+(uint64_t)(h-1)*j/(rows-1),w,1,pixels+(size_t)j*w*4,w*8);
    fprintf(stderr,"K450 OBS c=%llu op=%u role=%s rc=%d submits=%u/%u ns=%llu\n",
            (unsigned long long)content_commit,op,role,rc,before,lapis_gpu_submits(),(unsigned long long)(now_ns()-start));
    k445_texture(t,op,role,0,level);
    if(rc){++k450_active_errors;free(pixels);return;}
    unsigned zero=0,alpha0=0,nf=0;
    const unsigned mask=t->format==115?0x7fff:0xffff;
    for(size_t i=0;i<size/8;i++){
        const uint16_t *p=pixels+4*i;
        zero+=((p[0]|p[1]|p[2])&mask)==0;alpha0+=(p[3]&mask)==0;
        if(t->format==115)for(unsigned j=0;j<4;j++)nf+=(p[j]&0x7c00)==0x7c00;
    }
    fprintf(stderr,"K450 PIX c=%llu op=%u role=%s fmt=%u mip=%u layer=%u xy=%u,%u extent=%ux%u full=%u n=%zu zero=%u a0=%u nf=%u tag=%08x\n",
            (unsigned long long)content_commit,op,role,t->format,level+t->k445_base_level,t->k445_base_layer,
            x,y,w,h,full,size/8,zero,alpha0,nf,k450_tag(pixels,size));
    uLongf cap=compressBound(size);uint8_t *compressed=malloc(cap);
    if(compressed&&compress2(compressed,&cap,(const Bytef*)pixels,size,6)==Z_OK&&cap<=budget[bucket]-k450_dump_used[bucket]){
        k450_dump_used[bucket]+=cap;k450_active_bits|=1u<<bucket;
        uint32_t tag=k450_tag(compressed,cap);
        fprintf(stderr,"K450 DATA c=%llu op=%u role=%s raw=%zu z=%lu tag=%08x ztag=%08x\n",
                (unsigned long long)content_commit,op,role,size,(unsigned long)cap,k450_tag(pixels,size),tag);
        for(size_t off=0;off<cap;off+=64){
            size_t n=cap-off<64?cap-off:64;char hex[129],line[280];
            for(size_t j=0;j<n;j++)snprintf(hex+2*j,3,"%02x",compressed[off+j]);
            int len=snprintf(line,sizeof(line),"K450 HEX c=%llu op=%u role=%s off=%zu %s\n",
                    (unsigned long long)content_commit,op,role,off,hex);
            if(len>0&&(size_t)len<sizeof(line))(void)!write(2,line,(size_t)len);
        }
    }else{
        fprintf(stderr,"K450 DATA OMIT c=%llu op=%u role=%s raw=%zu budget=%zu\n",
                (unsigned long long)content_commit,op,role,size,budget[bucket]-k450_dump_used[bucket]);
        ++k450_active_errors;
    }
    fprintf(stderr,"K439R 30 chain snapshots=%u/%u/%u/%u/%u bits=%x errors=%u\n",
            k450_dump_count[0],k450_dump_count[1],k450_dump_count[2],k450_dump_count[3],k450_dump_count[4],k450_active_bits,k450_active_errors);
    free(compressed);free(pixels);
}
/* Exact six-index axis-aligned quad witness. Handle only verified vertex
 * interface and in-bounds bilinear footprints; otherwise emit a reason
 * and preserve the native blob for offline geometry reconstruction. */
struct k450_probe {unsigned x,y,sx,sy,covered;double u,v;};
static struct k450_probe k450_probes[5];
static unsigned k450_probe_count;
static bool k450_buf(const hakios_metal_buffer *b,uint64_t off,void *dst,size_t size)
{
    if(!b||!b->map||off>b->length||size>b->length-off)return false;
    memcpy(dst,(const uint8_t*)b->map+off,size);return true;
}
static bool k450_prepare_probes(const struct draw *d,unsigned op)
{
    k450_probe_count=0;
    const hakios_metal_texture *src=d->texs[34],*dst=d->target;
    if(!src||!dst||src->levels!=1||d->args.count!=6||d->args.index_size!=2||
       d->args.base_vertex||d->args.start||d->args.instances>1||!d->has_viewport||!d->has_scissor)return false;
    uint16_t ind[6];float m[16],t[4];double p[4][4];
    if(!k450_buf(d->bufs[62],d->args.ioff,ind,sizeof(ind))||ind[2]!=ind[3]||ind[0]!=ind[5]||
       !k450_buf(d->bufs[2],d->args.voffs[2],m,sizeof(m))||
       !k450_buf(d->bufs[3],d->args.voffs[3],t,sizeof(t)))return false;
    unsigned indexes[]={ind[0],ind[1],ind[2],ind[4]};
    for(unsigned i=0;i<4;i++){
        float pos[4],uv[2];uint64_t off=d->args.voffs[1]+(uint64_t)indexes[i]*48;
        if(off<d->args.voffs[1]||!k450_buf(d->bufs[1],off,pos,sizeof(pos))||
           !k450_buf(d->bufs[1],off+16,uv,sizeof(uv)))return false;
        double clip[4]={0};
        for(unsigned r=0;r<4;r++)for(unsigned j=0;j<4;j++)clip[r]+=(double)m[j*4+r]*pos[j];
        if(clip[3]!=1||clip[2]!=0)return false;
        p[i][0]=d->viewport[0]+(1+clip[0])*d->viewport[2]/2;
        p[i][1]=d->viewport[1]+(1-clip[1])*d->viewport[3]/2;
        p[i][2]=(double)uv[0]*t[0]+t[2];p[i][3]=(double)uv[1]*t[1]+t[3];
        for(unsigned k=0;k<4;k++)if(!isfinite(p[i][k]))return false;
    }
    if(p[0][0]!=p[3][0]||p[1][0]!=p[2][0]||p[0][1]!=p[1][1]||p[3][1]!=p[2][1]||
       p[0][2]!=p[3][2]||p[1][2]!=p[2][2]||p[0][3]!=p[1][3]||p[3][3]!=p[2][3]||
       p[1][0]<=p[0][0]||p[3][1]<=p[0][1])return false;
    fprintf(stderr,"K450 QUAD c=%llu op=%u xy=%g,%g-%g,%g uv=%g,%g-%g,%g\n",
           (unsigned long long)content_commit,op,p[0][0],p[0][1],p[2][0],p[2][1],p[0][2],p[0][3],p[2][2],p[2][3]);
    /* Three interior points and up to two preserved corners. */
    for(unsigned i=0;i<5;i++){
        double fx=i<3?(i+1)*.25:0,fy=i<3?(i+1)*.25:0;
        double x=i<3?floor(p[0][0]+(p[2][0]-p[0][0])*fx):(i==3?0:dst->width-1);
        double y=i<3?floor(p[0][1]+(p[2][1]-p[0][1])*fy):(i==3?0:dst->height-1);
        if(x<0||y<0||x>=dst->width||y>=dst->height)continue;
        x=floor(x);y=floor(y);
        bool covered=x+.5>p[0][0]&&x+.5<p[2][0]&&y+.5>p[0][1]&&y+.5<p[2][1]&&
               x>=d->scissor[0]&&y>=d->scissor[1]&&x<(uint64_t)d->scissor[0]+d->scissor[2]&&y<(uint64_t)d->scissor[1]+d->scissor[3]&&
               x+.5>=d->viewport[0]&&y+.5>=d->viewport[1]&&x+.5<d->viewport[0]+d->viewport[2]&&y+.5<d->viewport[1]+d->viewport[3];
        if(covered!=(i<3))continue;
        struct k450_probe probe={.x=(unsigned)x,.y=(unsigned)y,.covered=covered};
        if(covered){
            fx=(x+.5-p[0][0])/(p[2][0]-p[0][0]);fy=(y+.5-p[0][1])/(p[2][1]-p[0][1]);
            probe.u=p[0][2]+fx*(p[2][2]-p[0][2]);probe.v=p[0][3]+fy*(p[2][3]-p[0][3]);
            double sx=floor(probe.u*src->width-.5),sy=floor(probe.v*src->height-.5);
            if(sx<0||sy<0||sx+1>=src->width||sy+1>=src->height)continue;
            probe.sx=(unsigned)sx;probe.sy=(unsigned)sy;
            uint16_t pixels[16];
            unsigned before=lapis_gpu_submits();
            int rc=lapis_gpu_tex_read_level(src->device->gpu,src->t,0,probe.sx,probe.sy,2,2,pixels,16);
            fprintf(stderr,"K450 PROBE SRC c=%llu op=%u id=%u xy=%u,%u uv=%.9g,%.9g src=%u,%u extent=%ux%u rc=%d submits=%u/%u\n",
                (unsigned long long)content_commit,op,k450_probe_count,probe.x,probe.y,probe.u,probe.v,probe.sx,probe.sy,
                src->width,src->height,rc,before,lapis_gpu_submits());
            if(rc)continue;
            for(unsigned j=0;j<4;j++)fprintf(stderr,"K450 FOOT c=%llu op=%u id=%u tap=%u raw=%04x/%04x/%04x/%04x\n",
                (unsigned long long)content_commit,op,k450_probe_count,j,pixels[j*4],pixels[j*4+1],pixels[j*4+2],pixels[j*4+3]);
        }
        k450_probes[k450_probe_count++]=probe;
    }
    return k450_probe_count!=0;
}
static void k450_probe_pixels(const struct draw *d,unsigned op,const char *role)
{
    for(unsigned i=0;i<k450_probe_count;i++){
        const struct k450_probe *p=&k450_probes[i];uint16_t v[4]={0};
        const hakios_metal_texture *dst=d->target;unsigned before=lapis_gpu_submits();
        int rc=lapis_gpu_tex_read_level(dst->device->gpu,dst->t,d->levels[0],p->x,p->y,1,1,v,8);
        fprintf(stderr,"K450 PROBE %s c=%llu op=%u id=%u xy=%u,%u covered=%u raw=%04x/%04x/%04x/%04x rc=%d submits=%u/%u\n",
                role,(unsigned long long)content_commit,op,i,p->x,p->y,p->covered,v[0],v[1],v[2],v[3],rc,before,lapis_gpu_submits());
    }
}
static void k450_active_before(const struct draw *d,unsigned index)
{
    if(!d||!k450_chain_op(index))return;
    if(index==k450_chain.major){
        if(k450_prepare_probes(d,index))k450_probe_pixels(d,index,"BEFORE");
        else fprintf(stderr,"K450 PROBE OMIT c=%llu op=%u geometry\n",(unsigned long long)content_commit,index);
    }
    if(index==k450_chain.small[0])k450_full(d->target,d->levels[0],index,"small-before",0,NULL);
    if(index==k450_chain.ccl)k450_full(d->texs[34],0,index,"small-consumed",0,NULL);
    for(unsigned i=0;i<k450_chain.nmips;i++)if(index==k450_chain.mips[i]){
        uint32_t word=0;
        bool valid=k450_buf(d->bufs[32],d->args.foffs[1],&word,sizeof(word));
        fprintf(stderr,"K450 LOD c=%llu op=%u requested_valid=%u cpu_ubo=%08x dst=%u\n",
                (unsigned long long)content_commit,index,valid,word,d->levels[0]);
    }
    if(index==k450_chain.glass){
        const hakios_metal_texture *t=d->texs[k450_chain.glass_slot];
        for(unsigned i=0;t&&i<t->levels&&i<6;i++){
            char role[24];snprintf(role,sizeof(role),"glass-view-%u",i);
            k450_full(t,i,index,role,3,NULL);
        }
        k450_full(d->target,d->levels[0],index,"glass-before",4,d);
    }
}
static void k450_active_after(const struct draw *d,unsigned index,unsigned mask,unsigned store)
{
    if(!d||!k450_chain_op(index)||!store||!mask)return;
    if(index==k450_chain.major)k450_probe_pixels(d,index,"AFTER");
    if(index==k450_chain.small[0]||index==k450_chain.small[1])
        k450_full(d->target,d->levels[0],index,index==k450_chain.small[0]?"small-after-first":"small-after-last",0,NULL);
    if(index==k450_chain.ccl)k450_full(d->target,d->levels[0],index,"ccl-output",1,NULL);
    for(unsigned i=0;i<k450_chain.nmips;i++)if(index==k450_chain.mips[i])k450_full(d->target,d->levels[0],index,"blur-mip",2,NULL);
    if(index==k450_chain.glass)k450_full(d->target,d->levels[0],index,"glass-after",4,d);
}

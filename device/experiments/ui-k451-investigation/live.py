"""Stage intrusive K451-L probes in private copies of K450 Active."""
from pathlib import Path
import sys
out=Path(sys.argv[1])
here=Path(__file__).resolve().parent
def edit(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)

if sys.argv[2]=='mesa':
    p=out/'pan_csf.c'
    s=p.read_text()
    anchor='         struct pan_earlyzs_state earlyzs = pan_earlyzs_get('
    s=edit(s,anchor,r'''
         uint64_t key451; unsigned op451;
         if(lapis_k446_key(&key451,&op451)){
            const struct pipe_depth_stencil_alpha_state *z=&ctx->depth_stencil->base;
            fprintf(stderr,"K451 Z c=%llu op=%u depth=%u/%u/%u stencil=%u/%u always=%u oq=%u\n",
                (unsigned long long)key451,op451,
                z->depth_enabled,z->depth_func,z->depth_writemask,z->stencil[0].enabled,
                z->stencil[1].enabled,ctx->depth_stencil->zs_always_passes,has_oq);
         }
'''+anchor)
    anchor='static unsigned k450_fbd_count,k450_fbd_omitted;'
    s=edit(s,anchor,anchor+r'''
#if PAN_ARCH == 11
int lapis_k451_direct(struct pipe_resource *,unsigned,unsigned,void *);
int lapis_k451_direct(struct pipe_resource *p,unsigned x,unsigned y,void *dst)
{
    if(!p||p->format!=PIPE_FORMAT_R16G16B16A16_FLOAT||x>=p->width0||y>=p->height0||p->nr_samples>1)return -1;
    struct panfrost_resource *r=pan_resource(p);
    if(!r->bo||r->modifier||!r->bo->ptr.cpu||r->plane.base!=r->bo->ptr.gpu)return -2;
    const struct pan_image_slice_layout *sl=&r->plane.layout.slices[0];
    uint64_t pitch=sl->tiled_or_linear.row_stride_B,sz=panfrost_bo_size(r->bo);
    if(pitch<8ull*p->width0||sl->offset_B>=sz||8ull*(x+1)+pitch*y>sz-sl->offset_B)return -3;
    memcpy(dst,(const char*)r->bo->ptr.cpu+sl->offset_B+pitch*y+8*x,8);
    return 0;
}
#endif
''')
    p.write_text(s)
    p=out/'lapis_target.c'
    s=p.read_text()
    anchor='static _Thread_local unsigned k446_op;'
    s=edit(s,anchor,anchor+r'''
static _Thread_local bool measure451;
extern int lapis_k451_direct(struct pipe_resource *,unsigned,unsigned,void *);
PUBLIC int lapis_k451_probe(struct lapis_gpu *,struct lapis_gpu_tex *,unsigned,unsigned,void *);
PUBLIC int lapis_k451_probe(struct lapis_gpu *gpu,struct lapis_gpu_tex *t,unsigned x,unsigned y,void *dst){
   if(!dst){measure451=!!x;return 0;}
   if(!t||t->base_layer||t->base_level)return -4;
   lapis_lock(gpu,__func__);
   int rc=lapis_k451_direct(t->res,x,y,dst);
   lapis_unlock(gpu);
   return rc;
}
''')
    anchor='   cso_draw_vbo(lapis_cso, &info, 0, NULL, &draw, 1);'
    s=edit(s,anchor,r'''
   struct pipe_context *pc451=gpu->ctx;
   bool observe451=measure451&&k446_commit;
   measure451=false;
   struct pipe_query *q451=observe451&&pc451->create_query&&pc451->begin_query&&pc451->end_query&&pc451->get_query_result&&pc451->destroy_query?
      pc451->create_query(pc451,PIPE_QUERY_OCCLUSION_COUNTER,0):NULL;
   bool began451=q451&&pc451->begin_query(pc451,q451);
'''+anchor+r'''
   if(observe451){
      union pipe_query_result result451={0};
      bool ended=began451&&pc451->end_query(pc451,q451);
      bool ready=ended&&pc451->get_query_result(pc451,q451,true,&result451);
      fprintf(stderr,"K451 SAMPLES c=%llu op=%u begin=%u end=%u wait=%u ok=%u passed=%llu\n",
        (unsigned long long)k446_commit,k446_op,began451,ended,ended,ready,(unsigned long long)result451.u64);
      if(q451)pc451->destroy_query(pc451,q451);
   }
''')
    p.write_text(s)
elif sys.argv[2]=='core':
    p=out/'lapis_hakios_metal.c'
    s=p.read_text()
    a=s.index('static bool k450_prepare_probes(')
    b=s.index('static void k450_probe_pixels(',a)
    quad=s[a:b].replace('k450_prepare_probes(const struct draw *d,unsigned op)','k451_quad(const struct draw *d,unsigned op,unsigned first,unsigned x,unsigned y)')
    quad=edit(quad,'k450_probe_count=0;','if(k450_probe_count>=5||d->args.ioff>UINT64_MAX-2ull*first)return false;')
    quad=edit(quad,'d->args.count!=6','d->args.count<first+6')
    quad=edit(quad,'d->args.ioff,ind','d->args.ioff+first*2ull,ind')
    quad=quad[:quad.index('    fprintf(stderr,"K450 QUAD')]+'''
    for(unsigned once=0;once<1;once++){
        double fx,fy;
        if(x>=dst->width||y>=dst->height)return false;
'''+quad[quad.index('        bool covered='):]
    quad=edit(quad,'if(covered!=(i<3))continue;','if(!covered)return false;')
    quad=edit(quad,'return k450_probe_count!=0;','return once451;').replace('    for(unsigned once=', '    bool once451=false;\n    for(unsigned once=')
    quad=edit(quad,'k450_probes[k450_probe_count++]=probe;', 'k450_probes[k450_probe_count++]=probe;once451=true;')
    quad=edit(quad,'if(sx<0||sy<0||sx+1>=src->width||sy+1>=src->height)continue;',"""
            if(src->width<2||src->height<2||sx< -1||sy< -1||sx>=src->width||sy>=src->height)continue;
            /* Return a contiguous window including the boundary texel.
               Offline clamp-to-edge weights duplicate the edge, never wrap. */
            if(sx<0)sx=0;
            if(sy<0)sy=0;
            if(sx+1>=src->width)sx=src->width-2;
            if(sy+1>=src->height)sy=src->height-2;""")
    quad=edit(quad,'if(rc)continue;',r'''if(rc)continue;
            if(!k450_probe_count)fprintf(stderr,"K439R %02u taps c=%llu op=%u xy=%u/%u src=%u/%u a=%04x/%04x/%04x/%04x\n",
                op==k450_chain.small[0]?14:15,(unsigned long long)content_commit,op,x,y,probe.sx,probe.sy,pixels[3],pixels[7],pixels[11],pixels[15]);''')
    s=s[:b]+quad+s[b:]
    anchor='static void k450_active_before('
    s=edit(s,anchor,r'''
extern int lapis_k451_probe(struct lapis_gpu *,struct lapis_gpu_tex *,unsigned,unsigned,void *);
static void k451_small(const struct draw *d,unsigned index){
    const hakios_metal_texture *t=d->target;
    k450_probe_count=0;
    unsigned pts[5][2]={{0,0},{60,20},{0,185},{t->width/2,t->height/2},{t->width-1,t->height-1}};
    if(d->args.count<=96&&d->args.count%6==0)
       for(unsigned j=0;j<5;j++)for(unsigned k=0;k<d->args.count;k+=6)
          if(k451_quad(d,index,k,pts[j][0],pts[j][1]))break;
    fprintf(stderr,"K451 SMALL c=%llu op=%u probes=%u indices=%u\n",(unsigned long long)content_commit,index,k450_probe_count,d->args.count);
    k450_probe_pixels(d,index,"BEFORE");
    lapis_k446_focus(content_commit,index);
    lapis_k451_probe(t->device->gpu,t->t,1,0,NULL);
}
'''+anchor)
    anchor='    if(index==k450_chain.ccl)k450_full(d->texs'
    s=edit(s,anchor,'    if(index==k450_chain.small[0]||index==k450_chain.small[1])k451_small(d,index);\n'+anchor)
    anchor='        k450_full(d->target,d->levels[0],index,index==k450_chain.small[0]?"small-after-first":"small-after-last",0,NULL);'
    s=edit(s,anchor,'''    {
        lapis_k446_focus(content_commit,index);
'''+anchor+r'''
        lapis_k446_focus(0,0);
        k450_probe_pixels(d,index,"AFTER");
        for(unsigned j=0;j<k450_probe_count;j++){
            const struct k450_probe *p=&k450_probes[j];
            uint16_t v[4]={0};
            int rc=d->levels[0]?-5:lapis_k451_probe(d->target->device->gpu,d->target->t,p->x,p->y,v);
            fprintf(stderr,"K451 DIRECT c=%llu op=%u id=%u rc=%d raw=%04x/%04x/%04x/%04x\n",
                (unsigned long long)content_commit,index,j,rc,v[0],v[1],v[2],v[3]);
        }
    }''')
    anchor='    for(unsigned i=0;i<256;i++)if(k450_chain_op(i))k448_mark[i]=true;'
    s=edit(s,anchor,anchor+r'''
    const void *tracked[16]={k445_res(cb->ops[k450_chain.glass].draw->target)};
    unsigned nt=1,edges=0;
    for(unsigned j=k450_chain.glass+1;j<cb->num_ops&&j<512&&edges<32;j++){
        const struct op *o=&cb->ops[j];
        unsigned limit=nt;
        for(unsigned k=0;k<limit&&edges<32;k++){
            bool read=k445_reads(o,tracked[k]),write=k445_writes(o,tracked[k],false);
            if(!read&&!write)continue;
            const hakios_metal_texture *dest=o->draw?o->draw->target:o->kind==OP_BLIT?o->tb:NULL;
            const void *outres=k445_res(dest);
            fprintf(stderr,"K451 EDGE c=%llu op=%u src=%p read=%u overwrite_candidate=%u dst=%p sid=%u\n",
                (unsigned long long)content_commit,j,tracked[k],read,write,outres,dest?dest->surface:0);
            if(j<256)k448_mark[j]=true;
            edges++;
            if(read&&outres&&nt<16){
                unsigned h=0;while(h<nt&&tracked[h]!=outres)h++;
                if(h==nt)tracked[nt++]=outres;
            }
        }
    }
    fprintf(stderr,"K451 EDGE END edges=%u resources=%u ops=%u\n",edges,nt,cb->num_ops);''')
    # Keep late writer lines in the ring, reserve phase 3's two slots for source alpha.
    s=edit(s,'fprintf(stderr,"K439R %02u p=%u s=%u','if(phase!=3)fprintf(stderr,"K439R %02u p=%u s=%u')
    s=edit(s,'if (cb->content_trace) lapis_k446_focus(0,0);','if (cb->content_trace) {lapis_k451_probe(gpu,NULL,0,0,NULL);lapis_k446_focus(0,0);}')
    i=s.index('extern void lapis_k446_focus')
    s=s[:i]+'extern int lapis_k451_probe(struct lapis_gpu *,struct lapis_gpu_tex *,unsigned,unsigned,void *);\n'+s[i:]
    p.write_text(s)
else:raise ValueError(sys.argv[2])

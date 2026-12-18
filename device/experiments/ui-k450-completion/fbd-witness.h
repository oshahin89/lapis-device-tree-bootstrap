/* CPU descriptor witness. Scope is isolated fixture or selected live draw.
 * No additional GPU operation, wait, map or cache maintenance. */
#include <stdlib.h>
extern bool lapis_k446_key(uint64_t *,unsigned *);
extern void lapis_k446_bytes(const char *,unsigned long long,const char *,const void *,size_t);
static unsigned k450_fbd_count,k450_fbd_omitted;
static bool k450_fbd_scope(uint64_t *key,unsigned *op)
{
    const char *fixture=getenv("LAPIS_K447_CASE");
    if(fixture){*op=(unsigned)strtoul(fixture,NULL,10);*key=0x4b447000ull+*op;return true;}
    return lapis_k446_key(key,op);
}
static void k450_fbd_witness(struct panfrost_batch *batch,const struct pan_fb_info *fb,
                              const struct pan_fbd_descs *descs)
{
    uint64_t key=0;unsigned op=0;
    if(!k450_fbd_scope(&key,&op))return;
    unsigned n=__atomic_add_fetch(&k450_fbd_count,1,__ATOMIC_RELAXED);
    if(n>32){
        unsigned dropped=__atomic_add_fetch(&k450_fbd_omitted,1,__ATOMIC_RELAXED);
        if(dropped==1||dropped%32==0)fprintf(stderr,"K450 FBD OMIT count=%u\n",dropped);
        return;
    }
    pan_section_unpack(descs->fbd,FRAMEBUFFER,PARAMETERS,p);
    fprintf(stderr,"K450 FBD key=%llx op=%u batch=%llu addr=%llx size=%ux%u tile=%u packed_tile=%u rts=%u\n",
        (unsigned long long)key,op,(unsigned long long)batch->seqnum,(unsigned long long)batch->framebuffer.gpu,
        p.width,p.height,fb->tile_size,p.effective_tile_size,p.render_target_count);
    fprintf(stderr,"K450 BOUNDS batch=%llu fbd=%u,%u-%u,%u draw=%u,%u-%u,%u masks=%x/%x/%x/%x tem=0/0\n",
        (unsigned long long)batch->seqnum,p.bound_min_x,p.bound_min_y,p.bound_max_x,p.bound_max_y,
        batch->minx,batch->miny,batch->maxx,batch->maxy,batch->clear,batch->draws,batch->read,batch->resolve);
    char name[64];snprintf(name,sizeof(name),"fbd-%u-%llu",n,(unsigned long long)batch->seqnum);
    lapis_k446_bytes("BUF",key,name,descs->fbd,pan_size(FRAMEBUFFER));
    if(descs->zs_crc){
        snprintf(name,sizeof(name),"zs-%u-%llu",n,(unsigned long long)batch->seqnum);
        lapis_k446_bytes("BUF",key,name,descs->zs_crc,pan_size(ZS_CRC_EXTENSION));
    }
    for(unsigned i=0;i<fb->rt_count&&i<8;i++){
        const uint8_t *ptr=(const uint8_t*)descs->rts+i*pan_size(RENDER_TARGET);
        pan_unpack((const MALI_RENDER_TARGET_PACKED_T *)ptr,RENDER_TARGET,r);
        snprintf(name,sizeof(name),"rt-%u-%llu-%u",n,(unsigned long long)batch->seqnum,i);
        lapis_k446_bytes("BUF",key,name,ptr,pan_size(RENDER_TARGET));
        const struct pan_fb_color_attachment *rt=&fb->rts[i];
        if(!rt->view)continue;
        const struct pipe_surface *surf=&batch->key.cbufs[i];
        if(!surf->texture)continue;
        struct panfrost_resource *resource=pan_resource(surf->texture);
        struct panfrost_bo *bo=resource->bo;
        fprintf(stderr,"K450 RT batch=%llu rt=%u bo=%zu gen=%u va=%llx map=%p mod=%llx mip=%u layer=%u\n",
            (unsigned long long)batch->seqnum,i,panfrost_bo_handle(bo),bo->seqno,(unsigned long long)bo->ptr.gpu,
            bo->ptr.cpu,(unsigned long long)resource->modifier,rt->view->first_level,rt->view->first_layer_or_z_slice);
        fprintf(stderr,"K450 WB batch=%llu rt=%u clear=%u preload=%u discard=%u enable=%u base=%llx stride=%u clean=%u block=%u\n",
            (unsigned long long)batch->seqnum,i,rt->clear,rt->preload,rt->discard,r.rgb.write_enable,
            (unsigned long long)r.rgb.writeback_buffer.base,r.rgb.writeback_buffer.row_stride,
            r.rgb.clean_tile_write_enable,r.rgb.writeback_block_format);
    }
}

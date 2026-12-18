#if PAN_ARCH == 11
extern bool lapis_k446_key(uint64_t *,unsigned *);
static void
k446_bound_witness(struct panfrost_batch *batch)
{
   uint64_t c; unsigned op;
   static unsigned count;
   if (!lapis_k446_key(&c,&op) || count++>=16) return;
   struct panfrost_context *ctx=batch->ctx;
   struct pipe_rasterizer_state *rast=&ctx->rasterizer->base;
   fprintf(stderr,"K446 NATIVE c=%llu op=%u vs=%llx fs=%llx cull=%u front_ccw=%u discard=%u scissor=%u,%u-%u,%u clear=%x resolve=%x draws=%x\n",
      (unsigned long long)c,op,(unsigned long long)ctx->prog[MESA_SHADER_VERTEX]->bin.gpu,
      (unsigned long long)ctx->prog[MESA_SHADER_FRAGMENT]->bin.gpu,rast->cull_face,rast->front_ccw,
      rast->rasterizer_discard,ctx->scissor.minx,ctx->scissor.miny,ctx->scissor.maxx,ctx->scissor.maxy,
      batch->clear,batch->resolve,batch->draws);
   for (unsigned i=0;i<ctx->sampler_count[MESA_SHADER_FRAGMENT];++i) {
      const struct panfrost_sampler_state *s=ctx->samplers[MESA_SHADER_FRAGMENT][i];
      if (!s) continue;
      fprintf(stderr,"K446 SAMP c=%llu op=%u slot=%u min=%u mag=%u mip=%u wrap=%u/%u/%u norm=%u lod=%g/%g bias=%g\n",
        (unsigned long long)c,op,i,s->base.min_img_filter,s->base.mag_img_filter,s->base.min_mip_filter,
        s->base.wrap_s,s->base.wrap_t,s->base.wrap_r,s->base.unnormalized_coords==0,
        s->base.min_lod,s->base.max_lod,s->base.lod_bias);
   }
   for (unsigned i=0;i<ctx->sampler_view_count[MESA_SHADER_FRAGMENT];++i) {
      const struct panfrost_sampler_view *v=ctx->sampler_views[MESA_SHADER_FRAGMENT][i];
      if (!v || v->base.target==PIPE_BUFFER) continue;
      const struct panfrost_resource *r=pan_resource(v->base.texture);
      if (!r->bo) continue;
      fprintf(stderr,"K446 VIEW c=%llu op=%u slot=%u bo=%zu gen=%u fmt=%u mip=%u-%u layer=%u-%u swizzle=%u/%u/%u/%u desc=%llx\n",
        (unsigned long long)c,op,i,panfrost_bo_handle(r->bo),r->bo->seqno,v->base.format,
        v->base.u.tex.first_level,v->base.u.tex.last_level,v->base.u.tex.first_layer,v->base.u.tex.last_layer,
        v->base.swizzle_r,v->base.swizzle_g,v->base.swizzle_b,v->base.swizzle_a,(unsigned long long)v->state.gpu);
   }
}
#endif

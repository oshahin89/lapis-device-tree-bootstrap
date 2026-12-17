#if PAN_ARCH == 11
extern bool lapis_k442_trace_key(uint64_t *commit, unsigned *op);

/* Trace only the adapter-selected live commits. BO sequence numbers are
 * the driver's actual allocation generation. Views and descriptors are
 * observed as bound here, not inferred from the Metal wrapper. */
static void
lapis_k442_trace_views(struct panfrost_batch *batch)
{
   static unsigned budgets[2], retained[2][2];
   uint64_t commit;
   unsigned op;
   if (!lapis_k442_trace_key(&commit, &op))
      return;

   const unsigned phase = commit >= 105000000;
   unsigned *budget = &budgets[phase];
   const unsigned limit = phase ? 72 : 24;
   if (*budget >= limit)
      return;
   bool draw_logged = false;
   struct panfrost_context *ctx = batch->ctx;
   for (unsigned i = 0; i < ctx->sampler_view_count[MESA_SHADER_FRAGMENT] && *budget < limit; ++i) {
      struct panfrost_sampler_view *view = ctx->sampler_views[MESA_SHADER_FRAGMENT][i];
      if (!view || view->base.target == PIPE_BUFFER)
         continue;
      const struct pipe_sampler_view *v = &view->base;
      const struct panfrost_resource *src = pan_resource(v->texture);
      if (!src->bo)
         continue;

      unsigned alias = 0;
      for (unsigned j = 0; j < batch->key.nr_cbufs; ++j) {
         const struct pipe_surface *s = &batch->key.cbufs[j];
         if (s->texture && pan_resource(s->texture)->bo == src->bo)
            alias |= 1u << j;
      }
      if (!alias && v->u.tex.first_level == v->u.tex.last_level && !v->u.tex.first_level &&
          v->u.tex.first_layer == v->u.tex.last_layer && !v->u.tex.first_layer)
         continue;

      ++*budget;
      if (!draw_logged) {
         draw_logged = true;
         fprintf(stderr, "K442 DRAW c=%llu op=%u scissor=%u,%u-%u,%u clear=%x resolve=%x draws=%x\n",
                 (unsigned long long)commit, op, ctx->scissor.minx, ctx->scissor.miny,
                 ctx->scissor.maxx, ctx->scissor.maxy, batch->clear, batch->resolve, batch->draws);
         for (unsigned k = 0; k < ctx->sampler_count[MESA_SHADER_FRAGMENT]; ++k) {
            const struct panfrost_sampler_state *sampler = ctx->samplers[MESA_SHADER_FRAGMENT][k];
            if (sampler)
               fprintf(stderr, "K442 SAMP c=%llu op=%u slot=%u mip=%u clamp=%g/%g min=%u mag=%u bias=%g\n",
                       (unsigned long long)commit, op, k, sampler->base.min_mip_filter,
                       sampler->base.min_lod, sampler->base.max_lod, sampler->base.min_img_filter,
                       sampler->base.mag_img_filter, sampler->base.lod_bias);
         }
      }
      fprintf(stderr, "K442 VIEW c=%llu op=%u slot=%u res=%p view=%p bo=%zu gen=%u base=%llx desc=%llx mip=%u-%u layer=%u-%u fmt=%u target=%u alias=%x\n",
              (unsigned long long)commit, op, i, (const void *)src, (const void *)view,
              panfrost_bo_handle(src->bo), src->bo->seqno, (unsigned long long)view->texture_bo,
              (unsigned long long)view->state.gpu, v->u.tex.first_level, v->u.tex.last_level,
              v->u.tex.first_layer, v->u.tex.last_layer, v->format, v->target, alias);
      for (unsigned j = 0; j < batch->key.nr_cbufs; ++j) {
         const struct pipe_surface *s = &batch->key.cbufs[j];
         if (!s->texture)
            continue;
         const struct panfrost_resource *dst = pan_resource(s->texture);
         if (!dst->bo)
            continue;
         fprintf(stderr, "K442 RT c=%llu op=%u slot=%u res=%p bo=%zu gen=%u level=%u layer=%u-%u fmt=%u\n",
                 (unsigned long long)commit, op, j, (const void *)dst, panfrost_bo_handle(dst->bo),
                 dst->bo->seqno, s->level, s->first_layer, s->last_layer, s->format);
      }
      unsigned *saved = &retained[phase][!!alias];
      if (*saved < 2) {
         unsigned index = 4 * phase + 2 * !!alias + (*saved)++;
         fprintf(stderr, "K439R %02u view c=%llu op=%u s=%u bo=%zu g=%u m=%u-%u l=%u-%u a=%x\n",
                 index, (unsigned long long)commit, op, i, panfrost_bo_handle(src->bo), src->bo->seqno,
                 v->u.tex.first_level, v->u.tex.last_level, v->u.tex.first_layer, v->u.tex.last_layer, alias);
      }
   }
}
#endif

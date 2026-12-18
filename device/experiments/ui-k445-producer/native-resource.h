/* Measurement-only export, used by the focused native texture trace. */
#if PAN_ARCH == 11
void lapis_k445_log_resource(const struct pipe_resource *p, unsigned mip, unsigned layer,
                            uint64_t commit, unsigned op, const char *role, unsigned slot);
void
lapis_k445_log_resource(const struct pipe_resource *p, unsigned mip, unsigned layer,
                        uint64_t commit, unsigned op, const char *role, unsigned slot)
{
   if (!p || (p->target != PIPE_TEXTURE_2D && p->target != PIPE_TEXTURE_2D_ARRAY) ||
       mip > p->last_level || layer >= p->array_size)
      return;
   const struct panfrost_resource *r = (const struct panfrost_resource *)p;
   if (!r->bo)
      return;
   const struct pan_image_slice_layout *slice = &r->plane.layout.slices[mip];
   const unsigned pitch = r->modifier == DRM_FORMAT_MOD_LINEAR ?
      slice->tiled_or_linear.row_stride_B : 0;
   fprintf(stderr,"K445 BO c=%llu op=%u role=%s slot=%u res=%p bo=%zu gen=%u mip=%u layer=%u plane=0 fmt=%u pitch=%u mod=%llx base=%llx off=%llu layerstride=%llu valid=%u\n",
     (unsigned long long)commit,op,role,slot,(const void *)p,panfrost_bo_handle(r->bo),r->bo->seqno,
     mip,layer,p->format,pitch,(unsigned long long)r->modifier,(unsigned long long)r->plane.base,
     (unsigned long long)slice->offset_B,(unsigned long long)r->plane.layout.array_stride_B,
     (unsigned)BITSET_TEST(r->valid.data,mip));
}
#endif

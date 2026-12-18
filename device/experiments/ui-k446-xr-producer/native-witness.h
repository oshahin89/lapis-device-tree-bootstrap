/* Private capture of exact selected shader and host-visible binding data. */
static _Thread_local uint64_t k446_commit;
static _Thread_local unsigned k446_op;
PUBLIC void lapis_k446_focus(uint64_t commit,unsigned op);
PUBLIC void lapis_k446_focus(uint64_t commit,unsigned op)
{
   k446_commit=commit;
   k446_op=op;
}
PUBLIC bool lapis_k446_key(uint64_t *commit,unsigned *op);
PUBLIC bool lapis_k446_key(uint64_t *commit,unsigned *op)
{
   *commit=k446_commit; *op=k446_op;
   return k446_commit!=0;
}

PUBLIC void lapis_k446_bytes(const char *kind,unsigned long long key,const char *name,const void *bytes,size_t size);
PUBLIC void lapis_k446_bytes(const char *kind,unsigned long long key,const char *name,const void *bytes,size_t size)
{
   static size_t used[5];
   const unsigned bucket=!strcmp(kind,"AIR")?0:!strcmp(kind,"NIR")?1:!strcmp(kind,"META")?2:!strcmp(kind,"ISA")?3:4;
   const size_t limits[]={131072,65536,16384,65536,98304};
   size_t previous=__atomic_fetch_add(&used[bucket],size,__ATOMIC_RELAXED);
   if (previous>limits[bucket] || size>limits[bucket]-previous) {
      fprintf(stderr,"K446 OMIT kind=%s key=%llx name=%s size=%zu budget=%zu\n",kind,key,name,size,limits[bucket]);
      return;
   }
   const uint8_t *p=bytes;
   uint32_t tag=2166136261u;
   for (size_t i=0;i<size;++i) tag=(tag^p[i])*16777619u;
   fprintf(stderr,"K446 BLOB kind=%s key=%llx name=%s size=%zu tag=%08x\n",kind,key,name,size,tag);
   for (size_t i=0;i<size;i+=64) {
      char hex[129]; size_t n=MIN2(size-i,64);
      for (size_t j=0;j<n;++j) snprintf(hex+2*j,3,"%02x",p[i+j]);
      fprintf(stderr,"K446 HEX %s %llx %s %zu %s\n",kind,key,name,i,hex);
   }
}

static void
k446_render_witness(struct lapis_gpu_render *r,const struct lapis_gpu_draw_args *a)
{
   if (!k446_commit) return;
   static unsigned draws;
   if (draws++>=16) return;
   const bool producer=!strcmp(r->fs.entry,"TimgA2Xhfcu_Isrc") || !strcmp(r->fs.entry,"TimgA2Xhfcu_IsrcCcl");
   fprintf(stderr,"K446 DRAW c=%llu op=%u vs=%s fs=%s prim=%u start=%u count=%u instances=%u base_inst=%u indexed=%u index_size=%u index_off=%llu base_vertex=%d color_writes=%x\n",
      (unsigned long long)k446_commit,k446_op,r->vs.entry,r->fs.entry,a->mtl_prim,a->start,a->count,a->instances,
      a->base_instance,a->ibuf!=NULL,a->index_size,(unsigned long long)a->ioff,a->base_vertex,r->fs.color_writes);
   for (unsigned i=0;i<=r->blend.max_rt && i<8;++i) {
      const struct pipe_rt_blend_state *b=&r->blend.rt[i];
      fprintf(stderr,"K446 BLEND c=%llu op=%u rt=%u independent=%u enable=%u mask=%x rgb=%u/%u/%u alpha=%u/%u/%u\n",
        (unsigned long long)k446_commit,k446_op,i,r->blend.independent_blend_enable,b->blend_enable,b->colormask,
        b->rgb_func,b->rgb_src_factor,b->rgb_dst_factor,b->alpha_func,b->alpha_src_factor,b->alpha_dst_factor);
   }
   for (unsigned i=0;i<r->velems.count;++i) {
      const struct pipe_vertex_element *v=&r->velems.velems[i];
      fprintf(stderr,"K446 ATTR c=%llu op=%u attr=%u slot=%u format=%u off=%u stride=%u divisor=%u\n",
        (unsigned long long)k446_commit,k446_op,i,r->vb_buffer[v->vertex_buffer_index],v->src_format,
        v->src_offset,v->src_stride,v->instance_divisor);
   }
   if (!producer) return;
   struct lapis_gpu_stage *stages[]={&r->vs,&r->fs};
   static unsigned stage_dumps;
   for (unsigned i=0;i<2;++i) {
      struct lapis_gpu_stage *s=stages[i];
      if (s->k446_dumped || stage_dumps>=8) continue;
      s->k446_dumped=true; ++stage_dumps;
      unsigned long long key=(unsigned long long)(uintptr_t)s;
      fprintf(stderr,"K446 STAGE c=%llu op=%u key=%llx entry=%s air_size=%zu nir_inst=%u\n",
         (unsigned long long)k446_commit,k446_op,key,s->entry,s->k446_air_len,s->nir_instrs);
      if (s->k446_air) lapis_k446_bytes("AIR",key,s->entry,s->k446_air,s->k446_air_len);
      else fprintf(stderr,"K446 OMIT kind=AIR key=%llx name=%s size=%zu unavailable\n",key,s->entry,s->k446_air_len);
      if (s->nir_text && strlen(s->nir_text)<=65536)
         lapis_k446_bytes("NIR",key,s->entry,s->nir_text,strlen(s->nir_text));
      if (s->k446_meta && strlen(s->k446_meta)<=32768)
         lapis_k446_bytes("META",key,s->entry,s->k446_meta,strlen(s->k446_meta));
   }
   /* Offset-relative CPU witnesses, bounded, not a claim of GPU visibility. */
   for (unsigned stage=0;stage<2;++stage) {
      struct lapis_gpu_buf *const *bufs=stage?a->fbufs:a->vbufs;
      const uint64_t *offs=stage?a->foffs:a->voffs;
      unsigned captured=0;
      for (unsigned i=0;i<31 && captured<8;++i) {
         const struct lapis_gpu_buf *b=bufs[i];
         if (!b || !b->map || offs[i]>=b->size) continue;
         size_t cap=stage?512:4096;
         size_t n=MIN2(cap,b->size-offs[i]); ++captured;
         char name[40]; snprintf(name,sizeof(name),"op%u-s%u-b%u",k446_op,stage,i);
         fprintf(stderr,"K446 BUFFER c=%llu op=%u stage=%u slot=%u offset=%llu len=%zu available=%llu\n",
            (unsigned long long)k446_commit,k446_op,stage,i,(unsigned long long)offs[i],n,
            (unsigned long long)(b->size-offs[i]));
         lapis_k446_bytes("BUF",k446_commit,name,(uint8_t*)b->map+offs[i],n);
      }
   }
   if (a->ibuf && a->ibuf->map && a->ioff<a->ibuf->size) {
      size_t n=MIN2((size_t)a->count*a->index_size,a->ibuf->size-a->ioff);
      n=MIN2(n,4096);
      char name[40]; snprintf(name,sizeof(name),"op%u-indices",k446_op);
      lapis_k446_bytes("BUF",k446_commit,name,(uint8_t*)a->ibuf->map+a->ioff,n);
   }
}

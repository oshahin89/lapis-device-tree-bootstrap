#!/usr/bin/env python3
"""Add metadata-only resource identity and last transfer witnesses to K443."""
from pathlib import Path
import sys

out=Path(sys.argv[1])
d=Path(__file__).resolve().parent
k443=Path("artifacts/.gpu-k443-native-views.5xxIxE")
k442=Path("artifacts/.gpu-k442-live-views.59XDav")
s=(k443/"lapis_target.c").read_text()


def edit(a,b,n=1):
    global s
    if s.count(a)!=n:
        raise ValueError(f"Unexpected K443 context {a!r}: {s.count(a)}")
    s=s.replace(a,b)


edit("unsigned view_levels, base_level, base_layer; /* zero view_levels = original full resource */",
     """unsigned view_levels, base_level, base_layer; /* zero view_levels = original full resource */
   uint64_t witness_id, witness_parent, created_ns, transfer_ns, transfer_src;
   unsigned transfer_kind, transfer_level, transfer_layer, transfer_count;""")
anchor="/* XR10 in a 16-bit container"
edit(anchor,'''static uint64_t k445_next_texture;
static void
k445_created(struct lapis_gpu_tex *t, uint64_t parent)
{
   t->witness_id=__atomic_add_fetch(&k445_next_texture,1,__ATOMIC_RELAXED);
   t->witness_parent=parent;
   t->created_ns=os_time_get_nano();
}

static void
k445_transfer(struct lapis_gpu_tex *t,unsigned kind,unsigned level,unsigned layer,uint64_t source)
{
   t->transfer_ns=os_time_get_nano();
   t->transfer_count++;
   t->transfer_kind=kind;
   t->transfer_level=level;
   t->transfer_layer=layer;
   t->transfer_src=source;
}

'''+anchor)
edit("t->mtl_format = format;\n   return t;", "t->mtl_format = format;\n   k445_created(t,0);\n   return t;",3)
edit("t->base_layer = parent->base_layer + layer;", "t->base_layer = parent->base_layer + layer;\n   k445_created(t,parent->witness_id);")
edit("gpu->ctx->texture_subdata(gpu->ctx, tex->res, level + tex->base_level, PIPE_MAP_WRITE, &box, src, (unsigned)stride,\n                             (uintptr_t)image_stride);",
     """gpu->ctx->texture_subdata(gpu->ctx, tex->res, level + tex->base_level, PIPE_MAP_WRITE, &box, src, (unsigned)stride,
                             (uintptr_t)image_stride);
   k445_transfer(tex,1,level+tex->base_level,z+tex->base_layer,0);""")
edit("gpu->ctx->texture_subdata(gpu->ctx, tex->res, tex->base_level, PIPE_MAP_WRITE, &box, src, (unsigned)src_stride, 0);",
     """gpu->ctx->texture_subdata(gpu->ctx, tex->res, tex->base_level, PIPE_MAP_WRITE, &box, src, (unsigned)src_stride, 0);
   k445_transfer(tex,1,tex->base_level,tex->base_layer,0);""")
edit("dst->base_layer, src->res, src_level + src->base_level, &box);",
     """dst->base_layer, src->res, src_level + src->base_level, &box);
   k445_transfer(dst,2,dst_level+dst->base_level,dst->base_layer,src->witness_id);""")
edit("PIPE_TEX_FILTER_LINEAR);\n   lapis_unlock(gpu);\n}\n\n/* a region",
     """PIPE_TEX_FILTER_LINEAR);
   k445_transfer(tex,3,tex->base_level+1,tex->base_layer,tex->witness_id);
   lapis_unlock(gpu);
}

/* a region""")
edit("PUBLIC struct lapis_gpu_tex *lapis_gpu_tex_new(struct lapis_gpu *gpu,",
     """extern void lapis_k445_log_resource(const struct pipe_resource *, unsigned, unsigned,
                                      uint64_t,unsigned,const char *,unsigned);
PUBLIC void lapis_k445_tex_log(struct lapis_gpu *gpu,const struct lapis_gpu_tex *t,unsigned level,
                               uint64_t commit,unsigned op,const char *role,unsigned slot);
PUBLIC void
lapis_k445_tex_log(struct lapis_gpu *gpu,const struct lapis_gpu_tex *t,unsigned level,
                   uint64_t commit,unsigned op,const char *role,unsigned slot)
{
   if (!t || !t->res || level >= (t->view_levels?t->view_levels:t->res->last_level+1))
      return;
   lapis_lock(gpu,__func__);
   fprintf(stderr,"K445 TEX c=%llu op=%u role=%s slot=%u native=%p res=%p id=%llu parent=%llu created_ns=%llu base=%u layer=%u levels=%u fmt=%u transfer=%u count=%u abs_mip=%u abs_layer=%u source_id=%llu at_ns=%llu\\n",
      (unsigned long long)commit,op,role,slot,(const void *)t,(const void *)t->res,
      (unsigned long long)t->witness_id,(unsigned long long)t->witness_parent,(unsigned long long)t->created_ns,
      t->base_level,t->base_layer,t->view_levels?t->view_levels:t->res->last_level+1,t->mtl_format,
      t->transfer_kind,t->transfer_count,t->transfer_level,t->transfer_layer,
      (unsigned long long)t->transfer_src,(unsigned long long)t->transfer_ns);
   lapis_k445_log_resource(t->res,t->base_level+level,t->base_layer,commit,op,role,slot);
   lapis_unlock(gpu);
}

PUBLIC struct lapis_gpu_tex *lapis_gpu_tex_new(struct lapis_gpu *gpu,""")
(out/"lapis_target.c").write_text(s)
s=(k442/"pan_cmdstream.c").read_text()+"\n"+(d/"native-resource.h").read_text()
(out/"pan_cmdstream.c").write_text(s)
for name in ("pan_cmdstream.h","pan_lapis_txf.h"):
    (out/name).write_bytes((k442/name).read_bytes())

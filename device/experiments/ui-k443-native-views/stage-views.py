#!/usr/bin/env python3
"""Stage restricted, same-format, single-layer views on the K442 renderer."""
from pathlib import Path
import sys

out = Path(sys.argv[1])
gallium = Path("artifacts/.gpu-k432-mip-build.tlFLmZ/gallium/lapis_target.c")
core = Path("artifacts/.gpu-k433-source.SK6SiH/lapis_hakios_metal.c")


def replace(old, new):
    global text
    if text.count(old) != 1:
        raise ValueError(f"Unexpected renderer context {old!r}")
    text = text.replace(old, new)


text = gallium.read_text()
replace("unsigned mtl_format;              /* Metal's number (552/553: XR, written encoded) */",
        """unsigned mtl_format;              /* Metal's number (552/553: XR, written encoded) */
   unsigned view_levels, base_level, base_layer; /* zero view_levels = original full resource */""")
replace("PUBLIC void\nlapis_gpu_tex_free(", """static unsigned
lapis_tex_levels(const struct lapis_gpu_tex *t)
{
   return t->view_levels ? t->view_levels : t->res->last_level + 1;
}

PUBLIC struct lapis_gpu_tex *lapis_gpu_tex_new_view(struct lapis_gpu *gpu, struct lapis_gpu_tex *parent,
                                                    unsigned base, unsigned count, unsigned layer);
PUBLIC struct lapis_gpu_tex *
lapis_gpu_tex_new_view(struct lapis_gpu *gpu, struct lapis_gpu_tex *parent,
                       unsigned base, unsigned count, unsigned layer)
{
   if (!gpu || !parent || !count || base >= lapis_tex_levels(parent) ||
       count > lapis_tex_levels(parent) - base ||
       layer >= (parent->view_levels ? 1 : parent->res->array_size) ||
       (parent->res->target != PIPE_TEXTURE_2D && parent->res->target != PIPE_TEXTURE_2D_ARRAY))
      return NULL;
   struct lapis_gpu_tex *t = calloc(1, sizeof(*t));
   if (!t)
      return NULL;
   t->width = u_minify(parent->width, base);
   t->height = u_minify(parent->height, base);
   t->bpp = parent->bpp;
   t->mtl_format = parent->mtl_format;
   t->view_levels = count;
   t->base_level = parent->base_level + base;
   t->base_layer = parent->base_layer + layer;
   lapis_lock(gpu, __func__);
   pipe_resource_reference(&t->res, parent->res);
   struct pipe_sampler_view templ;
   u_sampler_view_default_template(&templ, t->res, t->res->format);
   templ.target = PIPE_TEXTURE_2D;
   templ.u.tex.first_level = t->base_level;
   templ.u.tex.last_level = t->base_level + count - 1;
   templ.u.tex.first_layer = templ.u.tex.last_layer = t->base_layer;
   t->view = gpu->ctx->create_sampler_view(gpu->ctx, t->res, &templ);
   if (!t->view)
      pipe_resource_reference(&t->res, NULL);
   lapis_unlock(gpu);
   if (!t->view) {
      free(t);
      return NULL;
   }
   return t;
}

PUBLIC void
lapis_gpu_tex_free(""")
replace("if (!tex || !w || !h || !d || level > tex->res->last_level)",
        "if (!tex || !w || !h || !d || level >= lapis_tex_levels(tex) ||\n       (tex->view_levels && (z || d != 1)))")
replace("u_box_3d((int)x, (int)y, (int)z, (int)w, (int)h, (int)d, &box);\n   lapis_lock(gpu, __func__);\n   gpu->ctx->texture_subdata(gpu->ctx, tex->res, level,",
        "u_box_3d((int)x, (int)y, (int)(z + tex->base_layer), (int)w, (int)h, (int)d, &box);\n   lapis_lock(gpu, __func__);\n   gpu->ctx->texture_subdata(gpu->ctx, tex->res, level + tex->base_level,")
replace("if (!tex || !tex->res->last_level)", "if (!tex || lapis_tex_levels(tex) <= 1)")
replace("util_gen_mipmap(gpu->ctx, tex->res, tex->res->format, 0, tex->res->last_level, 0, 0, PIPE_TEX_FILTER_LINEAR);",
        """util_gen_mipmap(gpu->ctx, tex->res, tex->res->format, tex->base_level,
                   tex->base_level + lapis_tex_levels(tex) - 1, tex->base_layer, tex->base_layer,
                   PIPE_TEX_FILTER_LINEAR);""")
replace("dst_level > dst->res->last_level || src_level > src->res->last_level",
        "dst_level >= lapis_tex_levels(dst) || src_level >= lapis_tex_levels(src)")
replace("u_box_2d((int)sx, (int)sy, (int)w, (int)h, &box);\n   lapis_lock(gpu, __func__);\n   gpu->ctx->resource_copy_region(gpu->ctx, dst->res, dst_level, dx, dy, 0, src->res, src_level, &box);",
        """u_box_3d((int)sx, (int)sy, (int)src->base_layer, (int)w, (int)h, 1, &box);
   lapis_lock(gpu, __func__);
   gpu->ctx->resource_copy_region(gpu->ctx, dst->res, dst_level + dst->base_level, dx, dy,
                                  dst->base_layer, src->res, src_level + src->base_level, &box);""")
replace("if (!tex || !dst || !w || !h || level > tex->res->last_level)", "if (!tex || !dst || !w || !h || level >= lapis_tex_levels(tex))")
replace("pipe_texture_map(gpu->ctx, tex->res, level, 0, PIPE_MAP_READ", "pipe_texture_map(gpu->ctx, tex->res, level + tex->base_level, tex->base_layer, PIPE_MAP_READ")
replace("u_box_2d((int)x, (int)y, (int)w, (int)h, &box);\n   lapis_lock(gpu, __func__);\n   gpu->ctx->texture_subdata(gpu->ctx, tex->res, 0,",
        "u_box_3d((int)x, (int)y, (int)tex->base_layer, (int)w, (int)h, 1, &box);\n   lapis_lock(gpu, __func__);\n   gpu->ctx->texture_subdata(gpu->ctx, tex->res, tex->base_level,")
replace("if (targets[i] && levels && levels[i] > targets[i]->res->last_level)",
        """if (targets[i] && ((levels && levels[i] >= lapis_tex_levels(targets[i])) ||
                         (targets[i]->view_levels && !(targets[i]->res->bind & PIPE_BIND_RENDER_TARGET))))""")
replace("fb.cbufs[i].level = (uint8_t)level;", """fb.cbufs[i].level = level + targets[i]->base_level;
      fb.cbufs[i].first_layer = fb.cbufs[i].last_layer = targets[i]->base_layer;""")
replace("if (!t)\n      return;\n   lapis_lock(gpu, __func__);\n   gpu->ctx->invalidate_resource(gpu->ctx, t->res);",
        """if (!t || t->view_levels)
      return; /* Resource-wide invalidation is too broad for a view. */
   lapis_lock(gpu, __func__);
   gpu->ctx->invalidate_resource(gpu->ctx, t->res);""")
replace("u_sampler_view_default_template(&templ, t->res, t->res->format);\n      t->view = gpu->ctx->create_sampler_view",
        """u_sampler_view_default_template(&templ, t->res, t->res->format);
      if (t->view_levels) {
         templ.target = PIPE_TEXTURE_2D;
         templ.u.tex.first_level = t->base_level;
         templ.u.tex.last_level = t->base_level + t->view_levels - 1;
         templ.u.tex.first_layer = templ.u.tex.last_layer = t->base_layer;
      }
      t->view = gpu->ctx->create_sampler_view""")
# Sample only the already-mapped CPU constant value for the known shader.
replace("PUBLIC int\nlapis_gpu_draw2(", """extern bool lapis_k442_trace_key(uint64_t *commit, unsigned *op);

static void
lapis_k443_trace_lod(const struct lapis_gpu_render *r, const struct lapis_gpu_draw_args *a)
{
   static unsigned counts[2];
   uint64_t commit;
   unsigned op;
   if (strcmp(r->fs.entry, "variable_blur_downsample_frag_lph") ||
       !lapis_k442_trace_key(&commit, &op))
      return;
   const unsigned phase = commit >= 105000000;
   struct lapis_gpu_buf *buf = a->fbufs[1];
   const uint64_t offset = a->foffs[1];
   if (counts[phase] >= 12 || !buf || !buf->map || offset > buf->size || buf->size - offset < 4)
      return;
   uint32_t bits;
   memcpy(&bits, (const uint8_t *)buf->map + offset, sizeof(bits));
   float lod;
   memcpy(&lod, &bits, sizeof(lod));
   fprintf(stderr, "K443 LOD c=%llu op=%u texture=3 sampler=1 cpu_ubo1=%08x value=%g\\n",
           (unsigned long long)commit, op, bits, lod);
   if (!counts[phase])
      fprintf(stderr, "K439R %02u lod c=%llu op=%u cpu_ubo1=%08x\\n",
              25 + phase, (unsigned long long)commit, op, bits);
   counts[phase]++;
}

PUBLIC int
lapis_gpu_draw2(""")
replace("lapis_lock(gpu, __func__);\n   int missing = bind_stage(gpu, MESA_SHADER_VERTEX",
        "lapis_lock(gpu, __func__);\n   lapis_k443_trace_lod(r, a);\n   int missing = bind_stage(gpu, MESA_SHADER_VERTEX")
(out / gallium.name).write_text(text)

text = core.read_text()
replace("unsigned depth;              /* a 3D texture's slices, an array's layers (6 for a cube), else 1 */",
        """unsigned depth;              /* a 3D texture's slices, an array's layers (6 for a cube), else 1 */
	hakios_metal_texture *view_parent; /* preserve ownership/accounting while a view is alive */""")
replace("free(t->backing_copy);\n\t\t__atomic_sub_fetch", "free(t->backing_copy);\n\t\ttexture_unref(t->view_parent);\n\t\t__atomic_sub_fetch")
replace("""EXPORT hakios_metal_texture *hakios_metal_texture_new_view(hakios_metal_texture *t, unsigned f, unsigned ty, unsigned bl,
    unsigned l, unsigned bs, unsigned s)
{ (void)t; (void)f; (void)ty; (void)bl; (void)l; (void)bs; (void)s; NOT_SERVED("a texture view"); return NULL; }""", """extern struct lapis_gpu_tex *lapis_gpu_tex_new_view(struct lapis_gpu *gpu, struct lapis_gpu_tex *parent,
    unsigned base, unsigned count, unsigned layer);
EXPORT hakios_metal_texture *
hakios_metal_texture_new_view(hakios_metal_texture *t, unsigned f, unsigned ty, unsigned bl,
    unsigned l, unsigned bs, unsigned s)
{
	if (!t || f != t->format || ty != 2 || (t->type != 2 && t->type != 3) ||
	    s != 1 || bs >= (t->depth ? t->depth : 1) || !l || bl >= t->levels ||
	    l > t->levels - bl || t->backing || t->surface || t->backing_surface || format_block_side(f) != 1) {
		fail("unsupported texture view: requires same-format native 2D or one 2D-array layer and valid mip range");
		return NULL;
	}
	hakios_metal_texture *v = calloc(1, sizeof(*v));
	if (!v)
		return NULL;
	v->t = lapis_gpu_tex_new_view(t->device->gpu, t->t, bl, l, bs);
	if (!v->t) {
		free(v);
		fail("panfrost could not create the requested sampler view");
		return NULL;
	}
	v->refs = 1;
	v->device = t->device;
	v->view_parent = texture_ref(t);
	v->type = ty;
	v->format = f;
	v->levels = l;
	v->width = t->width >> bl ? t->width >> bl : 1;
	v->height = t->height >> bl ? t->height >> bl : 1;
	v->depth = 1;
	v->usage = t->usage;
	v->bpp = t->bpp;
	return v;
}""")
# K442's later witness began at 105 seconds while the first recorded gesture
# arrived at 124. Keep the same limits but move the live window after 125 s.
replace("time < 105000000 || time > 145000000", "time < 125000000 || time > 155000000")
(out / core.name).write_text(text)

#!/usr/bin/env python3
"""Exercise the exact staged Gallium view constructor on a mocked resource."""
from pathlib import Path
import subprocess
import sys
import tempfile

source = (Path(sys.argv[1]) / "lapis_target.c").read_text()
start = source.index("static unsigned\nlapis_tex_levels(")
end = source.index("PUBLIC void\nlapis_gpu_tex_free", start)
body = source[start:end]
harness = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#define PUBLIC
enum { PIPE_TEXTURE_2D=2, PIPE_TEXTURE_2D_ARRAY=3, PIPE_TEXTURE_3D=4 };
struct pipe_resource { unsigned target,format,array_size,last_level,refs; };
struct pipe_sampler_view {
    unsigned target;
    union { struct { unsigned first_level,last_level,first_layer,last_layer; } tex; } u;
};
struct pipe_context {
    struct pipe_sampler_view *(*create_sampler_view)(struct pipe_context *,
        struct pipe_resource *, const struct pipe_sampler_view *);
};
struct lapis_gpu { struct pipe_context *ctx; };
struct lapis_gpu_tex {
    struct pipe_resource *res;
    struct pipe_sampler_view *view;
    unsigned width,height,bpp,mtl_format,view_levels,base_level,base_layer;
};
static unsigned locks, calls;
static bool fail_creation;
static struct pipe_sampler_view *make(struct pipe_context *c, struct pipe_resource *r,
        const struct pipe_sampler_view *v) {
    (void)c; (void)r;
    ++calls;
    if (fail_creation) return NULL;
    struct pipe_sampler_view *result=malloc(sizeof(*result));
    *result=*v;
    return result;
}
static unsigned u_minify(unsigned w,unsigned level) {return (w>>level)?w>>level:1;}
static void lapis_lock(struct lapis_gpu *g,const char *n) {(void)g;(void)n;++locks;}
static void lapis_unlock(struct lapis_gpu *g) {(void)g;assert(locks==1);--locks;}
static void pipe_resource_reference(struct pipe_resource **r,struct pipe_resource *new) {
    if (new) ++new->refs;
    if (*r) --(*r)->refs;
    *r=new;
}
static void u_sampler_view_default_template(struct pipe_sampler_view *v,
        struct pipe_resource *r,unsigned format) {
    (void)format; memset(v,0,sizeof(*v)); v->target=r->target;
    v->u.tex.last_level=r->last_level; v->u.tex.last_layer=r->array_size-1;
}
"""
harness += body + r"""
static void dispose(struct lapis_gpu_tex *t) {
    free(t->view); pipe_resource_reference(&t->res,NULL); free(t);
}
int main(void) {
    struct pipe_context ctx={.create_sampler_view=make}; struct lapis_gpu gpu={.ctx=&ctx};
    struct pipe_resource res={PIPE_TEXTURE_2D_ARRAY,56,4,5,1};
    struct lapis_gpu_tex parent={.res=&res,.width=64,.height=32,.bpp=8,.mtl_format=115};
    struct lapis_gpu_tex *v=lapis_gpu_tex_new_view(&gpu,&parent,2,3,3);
    assert(v && v->res==&res && res.refs==2 && v->width==16 && v->height==8);
    assert(v->view->target==PIPE_TEXTURE_2D && v->view->u.tex.first_level==2 &&
           v->view->u.tex.last_level==4 && v->view->u.tex.first_layer==3 && v->view->u.tex.last_layer==3);
    struct lapis_gpu_tex *n=lapis_gpu_tex_new_view(&gpu,v,2,1,0);
    assert(n && res.refs==3 && n->width==4 && n->height==2 && n->view->u.tex.first_level==4 &&
           n->view->u.tex.last_level==4 && n->view->u.tex.first_layer==3);
    assert(!lapis_gpu_tex_new_view(&gpu,v,3,1,0));
    assert(!lapis_gpu_tex_new_view(&gpu,v,2,2,0));
    assert(!lapis_gpu_tex_new_view(&gpu,v,0,0,0));
    assert(!lapis_gpu_tex_new_view(&gpu,v,0,1,1));
    assert(!lapis_gpu_tex_new_view(&gpu,&parent,0,1,4));
    assert(!lapis_gpu_tex_new_view(&gpu,&parent,~0u,1,0));
    assert(!lapis_gpu_tex_new_view(&gpu,&parent,0,~0u,0));
    assert(calls==2);
    fail_creation=true;
    assert(!lapis_gpu_tex_new_view(&gpu,&parent,0,1,0) && res.refs==3 && !locks);
    dispose(v); assert(res.refs==2 && n->res==&res && n->base_level==4);
    dispose(n); assert(res.refs==1 && !locks);
    res.target=PIPE_TEXTURE_3D;
    assert(!lapis_gpu_tex_new_view(&gpu,&parent,0,1,0));
    puts("PASS actual constructor nested ranges, layer identity, ownership, overflow and allocation failure");
}
"""
# Later validated renderers add a diagnostic witness ID without changing
# resource lifetime. Mock only this observational callback when present.
if "k445_created(t,parent->witness_id)" in body:
    harness = harness.replace("#include <assert.h>", "#include <assert.h>\n#include <stdint.h>")
    harness = harness.replace("unsigned width,height,bpp,mtl_format,view_levels,base_level,base_layer;",
                              "unsigned width,height,bpp,mtl_format,view_levels,base_level,base_layer; uint64_t witness_id;")
    harness = harness.replace("static unsigned locks, calls;",
                              "static void k445_created(struct lapis_gpu_tex *t,uint64_t parent){t->witness_id=parent+1;}\nstatic unsigned locks, calls;")
with tempfile.TemporaryDirectory() as tmp:
    c=Path(tmp)/"test.c"
    exe=Path(tmp)/"test"
    c.write_text(harness)
    subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror",str(c),"-o",str(exe)],check=True)
    subprocess.run([exe],check=True)

#!/usr/bin/env python3
from pathlib import Path
import sys
out=Path(sys.argv[1]);d=Path(__file__).resolve().parent
base=Path("artifacts/.gpu-k447-replay.HJIGoR")
s=(base/"lapis_hakios_metal.c").read_text()
def edit(a,b):
    global s
    assert s.count(a)==1,a
    s=s.replace(a,b)
# Declarations before the commit loop.
edit("static void k445_before_op(const struct op *o,unsigned index);",'''static void k445_before_op(const struct op *o,unsigned index);
static void k448_before(const struct op *,unsigned);
static void k448_after(hakios_metal_cb *,const struct op *,unsigned,unsigned);''')
edit("k445_before_op(o,i);","k445_before_op(o,i);\n                k448_before(o,i);")
edit("if (cb->content_trace && !cb->failed) k445_after_op(o,i);","if (cb->content_trace && !cb->failed) k445_after_op(o,i);\n            k448_after(cb,o,i,before);")
edit("static void content_end(void) { content_commit = 0; }",(d/"early.h").read_text()+"\nstatic void content_end(void) { content_commit = 0; k448_sid=0; }")
# Early selector replaces old 72s startup gate only in ordinary BackBoard mode.
edit("uint64_t time = target_us();\n\tconst bool startup",'''uint64_t time = target_us();
    k448_sid=0;
    if(mode==1){
        if(time>=95000000)return false;
        unsigned sid=k448_choose(cb,time);
        if(!sid)return false;
        content_read=false;content_reads=0;content_ops=0;content_test=false;
        memset(content_seen,0,sizeof(content_seen));
        cb->content_sid=sid;
        content_select_inputs(cb,sid);
        if(!cb->target_commit_us)cb->target_commit_us=time;
        content_commit=cb->target_commit_us;
        k448_plan(cb,sid);
        return true;
    }
    const bool startup''')
# Existing post-fence optional GPU readback was synchronization-changing.
edit("\tsample_xr_input(cb);","\t/* K448: the optional post-fence diagnostic GPU transfer is deliberately disabled. */")
# Sample the latest recorded candidate under a nonblocking lock, at the existing XR handoff.
edit("    p->sid, (unsigned long long)cb->target_commit_us, (unsigned long long)done,\n\t    (unsigned long long)at, (unsigned long long)target_us(), cb->xr_pitch,","    p->sid, (unsigned long long)cb->target_commit_us, (unsigned long long)done,\n\t    (unsigned long long)at, (unsigned long long)target_us(), cb->xr_pitch,")
edit("if (status != 0) {\n\t\tn = snprintf(line, sizeof(line),\n\t\t    \"tl: Xmeta", "if (status == 0) k448_last_writer(cb,p->sid);\n    if (status != 0) {\n\t\tn = snprintf(line, sizeof(line),\n\t\t    \"tl: Xmeta")
# Lifecycle metadata on exact full-sized surface imports and final unref.
anchor="/* bytes a pixel of MTLPixelFormat F"
edit(anchor,'''extern void lapis_k445_tex_log(struct lapis_gpu *,const struct lapis_gpu_tex *,unsigned,uint64_t,unsigned,const char *,unsigned);
static void k448_lifetime(const hakios_metal_texture *t,const char *role)
{
    static unsigned count;
    uint64_t time=target_us();
    if(strcmp(getprogname(),"backboardd") || time>=95000000 || !t || !t->surface ||
       (t->format!=552&&t->format!=553) || t->width!=1242 || t->height!=2688 ||
       __atomic_fetch_add(&count,1,__ATOMIC_RELAXED)>=24)return;
    fprintf(stderr,"K448 LIFE at=%llu sid=%u role=%s object=%p shadow=%u pitch=%u\\n",
        (unsigned long long)time,t->surface,role,(const void*)t,t->backing_surface!=NULL,t->pitch);
    lapis_k445_tex_log(t->device->gpu,t->t,0,time,UINT_MAX,role,t->surface);
}
'''+anchor)
edit("texture_refresh(c, NULL);\n\t\t\t\treturn c;","texture_refresh(c, NULL);\n                k448_lifetime(c,\"import-shadow\");\n\t\t\t\treturn c;")
edit("t->pitch = info[5];\n\treturn t;","t->pitch = info[5];\n    k448_lifetime(t,\"import\");\n\treturn t;")
edit("lapis_gpu_tex_free(t->device->gpu, t->t);","k448_lifetime(t,\"release\");\n        lapis_gpu_tex_free(t->device->gpu, t->t);")
# Early presentation alias sampling can start as soon as the original validated surface exists.
edit("if (at < 55000000)\n\t\treturn;","if (at < 30000000)\n\t\treturn;")
if "--active" in sys.argv[2:]:s="#define K448_ACTIVE 1\n"+s
(out/"lapis_hakios_metal.c").write_text(s)
# Same compiler: just expose effective native color mask for the accepted writer ledger.
s=(base/"lapis_target.c").read_text()
a="PUBLIC unsigned\nlapis_gpu_render_color_writes("
assert s.count(a)==1
s=s.replace(a,'''PUBLIC unsigned lapis_k448_rt_mask(struct lapis_gpu_render *r,unsigned i);
PUBLIC unsigned lapis_k448_rt_mask(struct lapis_gpu_render *r,unsigned i)
{
    if(!r||i>=8||!(r->fs.color_writes&(1u<<i)))return 0;
    return r->blend.rt[r->blend.independent_blend_enable?i:0].colormask;
}

'''+a)
(out/"lapis_target.c").write_text(s)
# The inherited full-surface hash is diagnostic. Avoid a synchronizing lock
# on every completed frame; keep only its existing bounded samples.
ca=Path("artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m").read_text()
start=ca.index("- (void)hakiosTraceDirectSurface\n{")
end=ca.index("\n- (void)hakiosShadow:",start)
method=ca[start:end]
old='''IOSurfaceGetBytesPerRow(_iosurface) < IOSurfaceGetWidth(_iosurface) * 4 ||
	    IOSurfaceLock(_iosurface, kIOSurfaceLockReadOnly, NULL) != kIOReturnSuccess)'''
new='''IOSurfaceGetBytesPerRow(_iosurface) < IOSurfaceGetWidth(_iosurface) * 4)'''
assert method.count(old)==1
method=method.replace(old,new)
method=method.replace("static unsigned screenCopies, screenCopyLogs;",'''static unsigned screenCopies, screenCopyLogs;
    const unsigned frame = __sync_add_and_fetch(&screenCopies, 1);
    const BOOL sample = frame <= 8 || frame % 30 == 0;
    if(!sample || __sync_fetch_and_add(&screenCopyLogs, 1)>=48) return;
    const IOSurfaceLockOptions opts=kIOSurfaceLockReadOnly|kIOSurfaceLockAvoidSync;
    if(IOSurfaceLock(_iosurface,opts,NULL)!=kIOReturnSuccess)return;''')
method=method.replace('const unsigned frame = __sync_add_and_fetch(&screenCopies, 1);\n\tconst BOOL sample = frame <= 8 || frame % 30 == 0;\n\tconst BOOL log = sample && pixels != NULL && __sync_fetch_and_add(&screenCopyLogs, 1) < 48;', 'const BOOL log=pixels!=NULL;')
# Only the diagnostic's two unlocks, not the production shadow path.
method=method.replace("IOSurfaceUnlock(_iosurface, kIOSurfaceLockReadOnly, NULL)","IOSurfaceUnlock(_iosurface, opts, NULL)")
assert method.count("const unsigned frame")==1 and method.count("IOSurfaceUnlock(_iosurface, opts, NULL)")==2
(out/"HakiosMetalCA.m").write_text(ca[:start]+method+ca[end:])

#!/usr/bin/env python3
"""Use K446 passive baseline; improve actual binary joins and early XR luminance witnesses."""
from pathlib import Path
import sys
d=Path(__file__).resolve().parent
out=Path(sys.argv[1])
base=Path("artifacts/.gpu-k446-xr-producer.gRvPb3")
def edit(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)
s=(base/"lapis_target.c").read_text()
# One write syscall per complete bounded line; tags still detect kernel-log loss.
s=edit(s,'fprintf(stderr,"K446 BLOB kind=%s key=%llx name=%s size=%zu tag=%08x\\n",kind,key,name,size,tag);',
'''char line[320];
   int len=snprintf(line,sizeof(line),"K446 BLOB kind=%s key=%llx name=%s size=%zu tag=%08x\\n",kind,key,name,size,tag);
   if(len>0 && (size_t)len<sizeof(line)) (void)!write(2,line,(size_t)len);''')
s=edit(s,'fprintf(stderr,"K446 HEX %s %llx %s %zu %s\\n",kind,key,name,i,hex);',
'''len=snprintf(line,sizeof(line),"K446 HEX %s %llx %s %zu %s\\n",kind,key,name,i,hex);
      if(len>0 && (size_t)len<sizeof(line)) (void)!write(2,line,(size_t)len);''')
s=edit(s,"if (!producer) return;",'if (!producer || getenv("LAPIS_K447_CASE")) return;')
s=edit(s,"   cso_draw_vbo(lapis_cso, &info, 0, NULL, &draw, 1);", """   const char *replay_case=getenv("LAPIS_K447_CASE");
   bool replay_scope=replay_case && !k446_commit;
   if(replay_scope) {
      unsigned c=(unsigned)strtoul(replay_case,NULL,10);
      lapis_k446_focus(0x4b447000ull+c,c);
      fprintf(stderr,"K447 REPLAYKEY case=%u c=%llu\\n",c,(unsigned long long)k446_commit);
      k446_render_witness(r,a);
   }
   cso_draw_vbo(lapis_cso, &info, 0, NULL, &draw, 1);
   if(replay_scope) lapis_k446_focus(0,0);""")
(out/"lapis_target.c").write_text(s)
s=(base/"pan_shader.c").read_text()
start=s.index("   const char *name=uncompiled->nir->info.name;")
end=s.index("   util_dynarray_fini(&res.binary);",start)
s=s[:start]+"   k447_record_code(state,res.binary.size);\n"+s[end:]
# Insert registry after includes and before first function, so types already declared.
anchor="static void\npanfrost_hash_nir"
if anchor not in s:
    # Find first existing helper, exact source inspected below.
    anchor="static struct panfrost_compiled_shader *"
assert s.count(anchor)>=1
s=s.replace(anchor,(d/"native-registry.h").read_text()+"\n"+anchor,1)
s="#include <pthread.h>\n"+s
(out/"pan_shader.c").write_text(s)
s=(base/"pan_cmdstream.c").read_text()
s=edit(s,"extern bool lapis_k446_key(uint64_t *,unsigned *);",
'''extern bool lapis_k446_key(uint64_t *,unsigned *);
extern void lapis_k447_dump_code(const struct panfrost_compiled_shader *,uint64_t,unsigned,unsigned);''')
s=edit(s,"   struct pipe_rasterizer_state *rast=&ctx->rasterizer->base;\n   fprintf(stderr,\"K446 NATIVE",
'''   struct pipe_rasterizer_state *rast=&ctx->rasterizer->base;
   lapis_k447_dump_code(ctx->prog[MESA_SHADER_VERTEX],c,op,0);
   lapis_k447_dump_code(ctx->prog[MESA_SHADER_FRAGMENT],c,op,1);
   fprintf(stderr,"K446 NATIVE''')
(out/"pan_cmdstream.c").write_text(s)
for name in ("pan_cmdstream.h","pan_lapis_txf.h"):
    (out/name).write_bytes((base/name).read_bytes())
s=(base/"lapis_hakios_metal.c").read_text()
# Sample existing mapped XR after the existing fence/lock, same grid as its fingerprint.
s=edit(s,"tag = xr_presentation_tag(base, stride, w, h);\n\t\t\t\tstatus = tag == xr_presentation_tag(base, stride, w, h) ? 0 : 4;",
'''tag = xr_presentation_tag(base, stride, w, h);
                status = tag == xr_presentation_tag(base, stride, w, h) ? 0 : 4;
                static unsigned k447_boot_stats,k447_late_stats;
                bool late=cb->target_commit_us>=125000000;
                unsigned *budget=late?&k447_late_stats:&k447_boot_stats;
                if(status==0 && __atomic_fetch_add(budget,1,__ATOMIC_RELAXED)<(late?8:24)) {
                    unsigned min=65535,max=0,zero=0,low=0,alpha_zero=0;
                    for(unsigned gy=0;gy<12;++gy) {
                        const volatile uint64_t *row=(const volatile uint64_t *)(base+(h*(2*gy+1)/24)*stride);
                        for(unsigned gx=0;gx<12;++gx) {
                            uint64_t value=row[w*(2*gx+1)/24];
                            unsigned r=value&65535,g=(value>>16)&65535,b=(value>>32)&65535,a=value>>48;
                            unsigned hi=r>g?r:g; if(b>hi)hi=b;
                            unsigned lo=r<g?r:g; if(b<lo)lo=b;
                            if(hi>max)max=hi;if(lo<min)min=lo;
                            zero+=hi==0;low+=hi<=512;alpha_zero+=a==0;
                        }
                    }
                    fprintf(stderr,"K447 XRGRID c=%llu sid=%u tag=%08x n=144 rgb_min=%u rgb_max=%u zero=%u le512=%u alpha0=%u\\n",
                        (unsigned long long)cb->target_commit_us,p->sid,tag,min,max,zero,low,alpha_zero);
                }''')
(out/"lapis_hakios_metal.c").write_text(s)

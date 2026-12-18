#!/usr/bin/env python3
"""Stage read-only shader/geometry witnesses over the exact K445 passive source."""
from pathlib import Path
import sys

out = Path(sys.argv[1])
d = Path(__file__).resolve().parent
base = Path("artifacts/.gpu-k445-producer.XnPhSq")

def replace(s, old, new):
    assert s.count(old) == 1, old
    return s.replace(old, new)

s = (base / "lapis_target.c").read_text()
s = replace(s, "char entry[40];", """char entry[40];
   uint8_t *k446_air;
   size_t k446_air_len;
   char *k446_meta;
   bool k446_dumped;""")
s = replace(s, "bool dump_nir = nir_dump_wanted;", """bool k446_target = !strcmp(entry, "VfxU10Xh") ||
      !strcmp(entry, "TimgA2Xhfcu_Isrc") || !strcmp(entry, "TimgA2Xhfcu_IsrcCcl");
   bool dump_nir = nir_dump_wanted || k446_target;
   if (k446_target) {
      st->k446_air_len = size;
      if (size <= 65536) {
         st->k446_air = malloc(size);
         if (st->k446_air) memcpy(st->k446_air,bc,size);
      }
      size_t n=0;
      FILE *f=open_memstream(&st->k446_meta,&n);
      if (f) {
         fprintf(f,"cache=%u constants=%u known=%u\\n",from_disk,opts.num_constants,known!=NULL);
         for (unsigned i=0;i<opts.num_constants && i<256;++i)
            fprintf(f,"fc index=%u supplied=%u bits=%llx\\n",opts.constants[i].index,
                    opts.constants[i].supplied,(unsigned long long)opts.constants[i].bits);
         if (known && known->bytes && known->len<=256) {
            fprintf(f,"known binding=%u len=%zu bytes=",known->binding,known->len);
            for (size_t i=0;i<known->len;++i) fprintf(f,"%02x",known->bytes[i]);
            fprintf(f," mask=");
            for (size_t i=0;i<known->len;++i) fprintf(f,"%c",!known->mask||known->mask[i]?'k':'.');
            fprintf(f,"\\n");
         }
         fclose(f);
      }
   }""")
s = replace(s, "free(r->vs.nir_text);", """free(r->vs.k446_air); free(r->fs.k446_air);
   free(r->vs.k446_meta); free(r->fs.k446_meta);
   free(r->vs.nir_text);""")
s = replace(s, "static void\nlapis_k443_trace_lod", (d/"native-witness.h").read_text()+"\nstatic void\nlapis_k443_trace_lod")
s = replace(s, "lapis_k443_trace_lod(r, a);", "lapis_k443_trace_lod(r, a);\n   k446_render_witness(r,a);")
(out/"lapis_target.c").write_text(s)

s=(base/"pan_cmdstream.c").read_text()
s=replace(s,"static inline void\npanfrost_update_shader_state", (d/"bound-witness.h").read_text()+"\nstatic inline void\npanfrost_update_shader_state")
s=replace(s,"if (frag)\n      lapis_k442_trace_views(batch);","if (frag) {\n      lapis_k442_trace_views(batch);\n      k446_bound_witness(batch);\n   }")
(out/"pan_cmdstream.c").write_text(s)
for name in ("pan_cmdstream.h","pan_lapis_txf.h"):
    (out/name).write_bytes((base/name).read_bytes())
# Record the exact cache-hit or freshly compiled binary before Mesa releases it.
s=Path("build/mesa26-linux/mesa-26.3.1/src/gallium/drivers/panfrost/pan_shader.c").read_text()
s=replace(s,"   util_dynarray_fini(&res.binary);", """   const char *name=uncompiled->nir->info.name;
   static unsigned k446_binary_count;
   if (name && (!strcmp(name,"VfxU10Xh") || !strcmp(name,"TimgA2Xhfcu_Isrc") ||
       !strcmp(name,"TimgA2Xhfcu_IsrcCcl")) && res.binary.size &&
       res.binary.size<=32768 && __atomic_fetch_add(&k446_binary_count,1,__ATOMIC_RELAXED)<12)
      lapis_k446_bytes("ISA",state->bin.gpu,name,res.binary.data,res.binary.size);
   util_dynarray_fini(&res.binary);""")
s='extern void lapis_k446_bytes(const char *,unsigned long long,const char *,const void *,__SIZE_TYPE__);\n'+s
(out/"pan_shader.c").write_text(s)

s=(base/"lapis_hakios_metal.c").read_text()
s=replace(s,"--producer;\n\t\tunsigned xr=i+1;", """--producer;
        bool xr_input_writer=false;
        for (unsigned j=0;j<producer;++j) {
            const struct op *up=&cb->ops[j];
            const struct draw *u=up->draw;
            if (up->kind!=OP_DRAW || !u || !u->target || u->target->format!=115 ||
                !u->texs[34] || (u->texs[34]->format!=552 && u->texs[34]->format!=553) ||
                !k445_reads(&cb->ops[producer],k445_res(u->target))) continue;
            char candidate[128]; k445_name(up,candidate);
            if (strstr(candidate,"+TimgA2Xhfcu_Isrc(")) { xr_input_writer=true; break; }
        }
        if (!xr_input_writer) {
            if(missed++<4) fprintf(stderr,"K446 MISS c=%llu no-direct-XR-producer\\n",(unsigned long long)content_commit);
            continue;
        }
        unsigned xr=i+1;""")
s=replace(s,"static void\nk445_before_op",'''extern void lapis_k446_focus(uint64_t,unsigned);
static void
k445_before_op''')
s=replace(s,"if (o->draw) k445_draw_metadata(o->draw,index);",'''if (o->draw) {
        k445_draw_metadata(o->draw,index);
        if (strstr(name,"+TimgA2Xhfcu_Isrc(") || strstr(name,"+TimgA2Xhfcu_IsrcCcl(") ||
            (index>=k445_xr && index<=k445_last_xr))
            lapis_k446_focus(content_commit,index);
    }''')
s=replace(s,"if (cb->content_trace && !cb->failed) k445_after_op(o,i);",
          "if (cb->content_trace) lapis_k446_focus(0,0);\n\t\t\tif (cb->content_trace && !cb->failed) k445_after_op(o,i);")
# Forward decl before the commit loop.
s=replace(s,"static void k445_before_op(const struct op *o,unsigned index);",
          "extern void lapis_k446_focus(uint64_t,unsigned);\nstatic void k445_before_op(const struct op *o,unsigned index);")
(out/"lapis_hakios_metal.c").write_text(s)
# Keep previous test modes callable, run only the nine new isolated fixtures.
test=(base/"lapis_content_test.m").read_text()
test=replace(test,'#include "lapis_test_air.h"','#include "lapis_test_air.h"\n#include "k446_xr_sample_bc.h"\n#include "k446_buffer_vs_bc.h"\n#include "k446_const_fs_bc.h"')
test=replace(test,"enum { GPU_INIT_FAILED = 3 };", (d/"fixture.h").read_text()+
'''\nstatic int k446_index(const char *mode) {
    if (strncmp(mode,"--xr-producer-",14) || strlen(mode)!=15 || mode[14]<'0' || mode[14]>'8') return -1;
    return mode[14]-'0';
}
enum { GPU_INIT_FAILED = 3 };''')
test=replace(test,'{ "tri_flat_vs", 0, tri_flat_vs_bc, sizeof(tri_flat_vs_bc) },',
'''{ "tri_flat_vs", 0, tri_flat_vs_bc, sizeof(tri_flat_vs_bc) },
            { "k446_xr_sample", 1, k446_xr_sample_bc, sizeof(k446_xr_sample_bc) },
            { "k446_buffer_vs", 0, k446_buffer_vs_bc, sizeof(k446_buffer_vs_bc) },
            { "k446_const_fs", 1, k446_const_fs_bc, sizeof(k446_const_fs_bc) },''')
test=replace(test,"int lod_case = lod_case_index(mode);",
'''int xr_case=k446_index(mode);
        if(xr_case>=0) return k446_fixture(device,library,(unsigned)xr_case)?0:1;
        int lod_case = lod_case_index(mode);''')
start=test.index("static int\nboot_isolated(void)")
end=test.index("\nint\nmain(",start)
test=test[:start]+'''static int
boot_isolated(void)
{
    const char *path="/hakios/bin/lapis_content_test";
    unsigned left=60;
    while(left) left=sleep(left);
    puts("K439R 31 K446 XR producer controls plus passive live shader evidence");
    unsigned passed=0,done=0,spawn_mask=0,wait_mask=0,timeout_mask=0,signal_mask=0,init_mask=0;
    for(unsigned i=0;i<9;++i) {
        char mode[32]; snprintf(mode,sizeof(mode),"--xr-producer-%u",i);
        char *const args[]={(char*)path,mode,NULL};
        pid_t pid=0,got=-1; int status=0,timed_out=0;
        int err=posix_spawn(&pid,path,NULL,NULL,args,environ);
        if(!err) {
            for(unsigned j=0;j<100;++j) {
                got=waitpid(pid,&status,WNOHANG);
                if(got==pid || (got<0&&errno!=EINTR)) break;
                usleep(250000);
            }
            if(got==0 || (got<0&&errno==EINTR)) {
                kill(pid,SIGKILL);
                do {got=waitpid(pid,&status,0);} while(got<0&&errno==EINTR);
                timed_out=1;
            }
        }
        done|=1u<<i;
        if(!err&&got==pid&&!timed_out&&WIFEXITED(status)&&WEXITSTATUS(status)==0) passed|=1u<<i;
        if(err) spawn_mask|=1u<<i;
        if(got==pid) wait_mask|=1u<<i;
        if(timed_out) timeout_mask|=1u<<i;
        if(got==pid&&WIFSIGNALED(status)) signal_mask|=1u<<i;
        if(got==pid&&WIFEXITED(status)&&WEXITSTATUS(status)==3) init_mask|=1u<<i;
        printf("K446 EXIT xr=%u spawn=%d wait=%u status=%d timeout=%d\\n",i,err,got==pid,status,timed_out);
        printf("K439R 29 K446 spawn_fail=%03x wait=%03x time=%03x signal=%03x init=%03x\\n",
            spawn_mask,wait_mask,timeout_mask,signal_mask,init_mask);
        printf("K439R 30 K446 done=%03x pass=%03x\\n",done,passed);
    }
    return passed==511?0:1;
}
'''+test[end:]
test=replace(test,'if (argc != 2 || (strcmp(argv[1], "--filtered-full-range")',
                  'if (argc != 2 || (k446_index(argv[1]) < 0 && strcmp(argv[1], "--filtered-full-range")')
test=replace(test,'if (lod_case >= 0 || chain_index(argv[1]) >= 0) {',
                  'if (lod_case >= 0 || chain_index(argv[1]) >= 0 || k446_index(argv[1])>=0) {')
(out/"lapis_content_test.m").write_text(test)

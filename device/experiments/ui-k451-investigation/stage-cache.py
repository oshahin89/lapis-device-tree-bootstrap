"""K451-only compile witnesses. Only operate in a new private staging directory."""
from pathlib import Path
import subprocess
import sys

here=Path(__file__).resolve().parent
out=Path(sys.argv[1]).resolve()
out.mkdir(mode=0o700,exist_ok=False)
subprocess.run([sys.executable,here.parent/'ui-k450-completion/stage-gallium.py',out],check=True)


def insert(path,anchor,extra):
    s=path.read_text()
    if s.count(anchor)!=1:
        raise RuntimeError(f'unexpected source {path.name}')
    path.write_text(s.replace(anchor,anchor+extra))


# Count successful results separately from attempts and disk misses.
insert(out/'lapis_target.c','static unsigned k450_cache_graphics, k450_cache_first[2];',r"""
static unsigned k451_first_compiled[2];
void lapis_k451_compiled(unsigned kind);
void lapis_k451_compiled(unsigned kind)
{
   if (kind>1 || __atomic_exchange_n(&k451_first_compiled[kind],1,__ATOMIC_RELAXED)) return;
   struct timespec t;
   if (clock_gettime(CLOCK_MONOTONIC,&t)) return;
   fprintf(stderr,"K451 COMPILED pid=%d kind=%u at=%llu\n",getpid(),kind,
           (unsigned long long)t.tv_sec*1000000+t.tv_nsec/1000);
}
""")
insert(out/'lapis_target.c','nir = air_to_nir(mem, bc, size, entry, &opts, gpu->screen->nir_options[want], &info, &why);',
       '\n      if (nir) lapis_k451_compiled(0);')
insert(out/'pan_shader.c','extern void lapis_k450_cache_after(unsigned,bool);',
       '\nextern void lapis_k451_compiled(unsigned);')
insert(out/'pan_shader.c','&state->key, req_local_mem, &res);',
       '\n      if (res.binary.size) lapis_k451_compiled(1);')

# Independent graphics clock, even when launchd removed the runtime file.
insert(out/'lapis_target.c','uint64_t at=k450_cache_clock();\n    fprintf(stderr,"K450 CACHE graphics pid=%d at=%llu %s\\n",getpid(),(unsigned long long)at,marker);',
       '\n    fprintf(stderr,"K451 START pid=%d at=%llu bb=%d\\n",getpid(),(unsigned long long)at,k450_is_backboard());')

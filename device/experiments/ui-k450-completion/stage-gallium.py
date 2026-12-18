#!/usr/bin/env python3
"""Stage shared K450 native cache witnesses from the exact K448 Gallium."""
from pathlib import Path
import sys

out=Path(sys.argv[1])
base=Path("artifacts/.gpu-k448-nonfinite.8jSfiU")
prior=Path("artifacts/.gpu-k447-replay.HJIGoR")
source=Path("device/experiments/shader-cache")


def edit(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)


target=(base/"lapis_target.c").read_text()
target=edit(target,"static const driOptionDescription panfrost_options[]", (source/"witness.h").read_text()+"\nstatic const driOptionDescription panfrost_options[]")
# All screen entry points use the same persistent path. Read-only Mesa seed
# caches are explicitly not imported into a cold experimental environment.
target=edit(target,"   int fd = lapis_drm_open();","""   k450_graphics_start();
   if (setenv("MESA_SHADER_CACHE_DIR", "/private/var/mobile/Library/LapisShaders/mesa", 1))
      fprintf(stderr,"K439R 21 cache NOT_VERIFIED_COLD mesa_path\\n");
   if (getenv("MESA_DISK_CACHE_READ_ONLY_FOZ_DBS") ||
       getenv("MESA_DISK_CACHE_READ_ONLY_FOZ_DBS_DYNAMIC_LIST")) {
      fprintf(stderr,"K439R 21 cache NOT_VERIFIED_COLD unexpected_readonly_seed\\n");
      unsetenv("MESA_DISK_CACHE_READ_ONLY_FOZ_DBS");
      unsetenv("MESA_DISK_CACHE_READ_ONLY_FOZ_DBS_DYNAMIC_LIST");
   }
   int fd = lapis_drm_open();""")
target=edit(target,'      setenv("MESA_SHADER_CACHE_DIR", "/private/var/mobile/Library/LapisShaders/mesa", 0);','      /* cache path and first graphics witness are owned by lapis_gallium_screen */')
target=edit(target,"      nir = spec_load(mem, gpu, want, spec_sha, &info);","""      lapis_k450_cache_before(0);
      nir = spec_load(mem, gpu, want, spec_sha, &info);
      lapis_k450_cache_after(0,nir!=NULL);""")
target=edit(target,"   if (!nir && want == MESA_SHADER_FRAGMENT && known && !entry && consts_desc)\n      nir = fs_cache_get(mem, fs_key(bc, size, consts_desc->fs_consts, consts_desc->num_fs_consts), size, &info);\n   if (!nir)\n      nir = air_to_nir(mem, bc, size, entry, &opts, gpu->screen->nir_options[want], &info, &why);",
"""   if (!nir && want == MESA_SHADER_FRAGMENT && known && !entry && consts_desc) {
      nir = fs_cache_get(mem, fs_key(bc, size, consts_desc->fs_consts, consts_desc->num_fs_consts), size, &info);
      if (nir) k450_air_event(true);
   }
   if (!nir) {
      k450_air_event(false);
      nir = air_to_nir(mem, bc, size, entry, &opts, gpu->screen->nir_options[want], &info, &why);
   }""")
target=edit(target,'   if (!counts[phase])\n      fprintf(stderr, "K439R %02u lod c=%llu op=%u cpu_ubo1=%08x\\n",\n              25 + phase, (unsigned long long)commit, op, bits);',"   /* slots 25/26 are reserved for K450 completion; K443 LOD remains in ring. */")
target=edit(target,"   k445_transfer(tex,1,level+tex->base_level,z+tex->base_layer,0);",
"""   k445_transfer(tex,1,level+tex->base_level,z+tex->base_layer,0);
   const char *fixture=getenv("LAPIS_K447_CASE");
   if(fixture){
      unsigned run=(unsigned)strtoul(fixture,NULL,10);
      lapis_k445_log_resource(tex->res,level+tex->base_level,z+tex->base_layer,0x4b447000ull+run,run,"k450-upload",0);
   }""")
target=edit(target,"   if (map) {\n      for (unsigned r = 0; r < util_format_get_nblocksy(format, h); r++)\n         memcpy((uint8_t *)dst + r * dst_stride, map + r * xfer->stride, row_bytes);",
"""   const char *fixture=getenv("LAPIS_K447_CASE");
   if(fixture){
      unsigned run=(unsigned)strtoul(fixture,NULL,10);
      fprintf(stderr,"K450 MAP run=%u res=%p mip=%u layer=%u map=%p transfer=%p pitch=%u region=%u,%u,%u,%u\\n",
              run,(void*)tex->res,level+tex->base_level,tex->base_layer,(const void*)map,(void*)xfer,
              map?xfer->stride:0,x,y,w,h);
      lapis_k445_log_resource(tex->res,level+tex->base_level,tex->base_layer,0x4b447000ull+run,run,"k450-read",0);
   }
   if (map) {
      for (unsigned r = 0; r < util_format_get_nblocksy(format, h); r++)
         memcpy((uint8_t *)dst + r * dst_stride, map + r * xfer->stride, row_bytes);""")
(out/"lapis_target.c").write_text(target)
shader=(prior/"pan_shader.c").read_text()
shader=edit(shader,"#include <pthread.h>","#include <pthread.h>\n#include <stdbool.h>\nextern void lapis_k450_cache_before(unsigned);\nextern void lapis_k450_cache_after(unsigned,bool);")
shader=edit(shader,"   if (!panfrost_disk_cache_retrieve(screen->disk_cache, uncompiled,\n                                     &state->key, &res)) {",
"""   lapis_k450_cache_before(1);
   bool k450_hit=panfrost_disk_cache_retrieve(screen->disk_cache, uncompiled,
                                             &state->key, &res);
   lapis_k450_cache_after(1,k450_hit);
   if (!k450_hit) {""")
(out/"pan_shader.c").write_text(shader)

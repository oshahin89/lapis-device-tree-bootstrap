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

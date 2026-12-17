/* Translate the exact K433 AIR shader and compile it for Valhall. */
#include "compiler/glsl_types.h"
#include "nir_air.h"
#include "nir_builder.h"
#include "panfrost/compiler/pan_compiler.h"
#include "panfrost/compiler/pan_nir.h"
#include "panfrost/model/pan_model.h"
#include "util/u_dynarray.h"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static unsigned
io_slots(const struct glsl_type *type, UNUSED bool bindless)
{
   return glsl_count_attribute_slots(type, false);
}

static bool
bind_fetch(nir_builder *b, nir_tex_instr *tex, UNUSED void *data)
{
   /* The K433 regression uses texture 0; Gallium assigns these two tables. */
   assert(tex->op == nir_texop_txf && tex->texture_index == 0);
   b->cursor = nir_before_instr(&tex->instr);
   nir_tex_instr_add_src(tex, nir_tex_src_texture_handle,
                        pan_nir_res_handle(b, 4, 0, NULL));
   nir_tex_instr_add_src(tex, nir_tex_src_sampler_handle,
                        pan_nir_res_handle(b, 3, 0, NULL));
   return true;
}

int
main(int argc, char **argv)
{
   assert(argc == 3);
   unsigned arch = strtoul(argv[1], NULL, 10);
   FILE *fp = fopen(argv[2], "rb");
   unsigned char data[8192];
   assert(fp);
   size_t size = fread(data, 1, sizeof(data), fp);
   assert(feof(fp) && size > 0);
   fclose(fp);

   glsl_type_singleton_init_or_ref();
   const char *error = NULL;
   const struct air_to_nir_options options = {0};
   struct air_shader_info air_info = {0};
   const uint64_t gpu_id = arch == 11 ? 0xb8a31030ull : (uint64_t)arch << 28;
   nir_shader *shader = air_to_nir(NULL, data, size, NULL, &options,
      pan_get_nir_shader_compiler_options(arch, MESA_SHADER_FRAGMENT, false), &air_info, &error);
   if (!shader) {
      fprintf(stderr, "AIR translation: %s\n", error);
      return 1;
   }
   NIR_PASS(_, shader, nir_lower_system_values);
   pan_preprocess_nir(shader, arch);
   NIR_PASS(_, shader, nir_lower_io, nir_var_shader_in | nir_var_shader_out,
            io_slots, nir_lower_io_use_interpolated_input_intrinsics);
   NIR_PASS(_, shader, nir_opt_constant_folding);
   nir_shader_tex_pass(shader, bind_fetch, nir_metadata_control_flow, NULL);

   const struct pan_varying_layout varying = {0};
   struct pan_compile_inputs inputs = {
      .arch = arch,
      .varying_layout = &varying,
   };
   struct pan_shader_info info;
   pan_postprocess_nir(shader, &inputs, &info);
   nir_print_shader(shader, stdout);

   struct util_dynarray binary = {0};
   pan_shader_compile(shader, &inputs, &binary, &info);
   pan_disassemble(stdout, binary.data, binary.size, gpu_id, true);
   util_dynarray_fini(&binary);
   ralloc_free(shader);
   glsl_type_singleton_decref();
   return 0;
}

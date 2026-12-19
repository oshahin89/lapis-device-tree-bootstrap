/* Decode each retained fixture with the generated architecture-11 unpackers. */
#include <assert.h>
#include <stdio.h>
#include "genxml/v11_pack.h"
int main(void) {
    for (int run=0;run<10;run++) {
        union {MALI_FRAMEBUFFER_PARAMETERS_PACKED_T packed; unsigned char raw[128];} f;
        struct MALI_FRAMEBUFFER_PARAMETERS p={0};
        assert(fread(f.raw,1,128,stdin)==128);
        MALI_FRAMEBUFFER_PARAMETERS_unpack(&f.packed,&p);
        assert(p.width==192 && p.height==192 && p.effective_tile_size==1024);
        assert(!p.bound_min_x && !p.bound_min_y && p.bound_max_x==191 && p.bound_max_y==191);
        assert(p.render_target_count==2 && !p.internal_layer_index);
        for(unsigned i=0;i<2;i++){
            MALI_RENDER_TARGET_PACKED_T data;
            struct MALI_RENDER_TARGET rt={0};
            assert(fread(&data,1,64,stdin)==64);
            MALI_RENDER_TARGET_unpack(&data,&rt);
            assert(rt.rgb.write_enable && rt.rgb.writeback_buffer.row_stride==1536);
            uint64_t addr=run==7?(i?0x7ffffe460000ull:0x7ffffe4a8000ull)
                                :(i?0x7ffffe530000ull:0x7ffffe578000ull);
            assert(rt.rgb.writeback_buffer.base==addr);
        }
    }
    assert(getchar()==EOF);
}

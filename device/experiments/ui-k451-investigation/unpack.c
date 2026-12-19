/* Input via stdin only, actual Active batch 3716, no binary output. */
#include <assert.h>
#include <stdio.h>
#include "genxml/v11_pack.h"
int main(void)
{
    union { unsigned char raw[128]; MALI_FRAMEBUFFER_PARAMETERS_PACKED_T params; } f;
    struct MALI_FRAMEBUFFER_PARAMETERS p={0};
    assert(fread(f.raw,1,sizeof(f.raw),stdin)==sizeof(f.raw));
    MALI_FRAMEBUFFER_PARAMETERS_unpack(&f.params,&p);
    assert(p.width==1242 && p.height==2688 && p.effective_tile_size==512);
    assert(!p.bound_min_x && !p.bound_min_y && p.bound_max_x==1241 && p.bound_max_y==2687);
    assert(p.render_target_count==3);
    const uint64_t base[]={0x7ffffe200000ull,0x7ffff8600000ull,0x7ffff7800000ull};
    for(unsigned i=0;i<3;i++){
        MALI_RENDER_TARGET_PACKED_T data;
        struct MALI_RENDER_TARGET rt={0};
        assert(fread(&data,1,sizeof(data),stdin)==64);
        MALI_RENDER_TARGET_unpack(&data,&rt);
        assert(rt.rgb.write_enable && rt.rgb.writeback_buffer.base==base[i]);
        assert(rt.rgb.writeback_buffer.row_stride==(i==2?4992:9984));
    }
    assert(getchar()==EOF);
    puts("PASS batch 3716 XR framebuffer and three RTs, not the 64x192 target");
}

/* Actual Mesa architecture 11 generated pack/unpack round trip. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "genxml/v11_pack.h"
int main(void)
{
    MALI_FRAMEBUFFER_PARAMETERS_PACKED_T fb={0};
    struct MALI_FRAMEBUFFER_PARAMETERS p={MALI_FRAMEBUFFER_PARAMETERS_header};
    p.width=192;p.height=192;p.bound_min_x=0;p.bound_min_y=0;
    p.bound_max_x=191;p.bound_max_y=191;p.effective_tile_size=1024;
    p.render_target_count=2;p.color_buffer_allocation=16384;
    MALI_FRAMEBUFFER_PARAMETERS_pack(&fb,&p);
    struct MALI_FRAMEBUFFER_PARAMETERS q={0};
    MALI_FRAMEBUFFER_PARAMETERS_unpack(&fb,&q);
    assert(q.width==192&&q.height==192&&q.bound_max_x==191&&q.bound_max_y==191);
    assert(q.effective_tile_size==1024&&q.render_target_count==2&&q.color_buffer_allocation==16384);
    MALI_RENDER_TARGET_PACKED_T packed={0};
    struct MALI_RENDER_TARGET r={MALI_RENDER_TARGET_header};
    r.rgb.write_enable=true;
    r.rgb.writeback_buffer.base=0x7fffec000000ull;
    r.rgb.writeback_buffer.row_stride=1536;
    r.rgb.writeback_buffer.surface_stride=294912;
    MALI_RENDER_TARGET_pack(&packed,&r);
    struct MALI_RENDER_TARGET result={0};
    MALI_RENDER_TARGET_unpack(&packed,&result);
    assert(result.rgb.write_enable&&result.rgb.writeback_buffer.base==0x7fffec000000ull);
    assert(result.rgb.writeback_buffer.row_stride==1536&&result.rgb.writeback_buffer.surface_stride==294912);
    puts("PASS actual Valhall v11 FBD/RT pack and unpack");
}

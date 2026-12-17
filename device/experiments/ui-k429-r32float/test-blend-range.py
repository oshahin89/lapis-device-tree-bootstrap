#!/usr/bin/env python3
"""Compile the exact blend setup from the old and fixed Mesa source."""
from pathlib import Path
import subprocess
import sys
import tempfile


def setup_block(source):
    begin = source.index("   if (desc && desc->num_rt) {", source.index("\nlapis_gpu_render_new2("))
    end = source.index("   /* colour attachment 0", begin)
    return source[begin:end]


harness = """
#include <assert.h>
#include <stdio.h>

#define MIN2(a, b) ((a) < (b) ? (a) : (b))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
enum { PIPE_MASK_R = 1, PIPE_MASK_G = 2, PIPE_MASK_B = 4, PIPE_MASK_A = 8 };
struct pipe_rt_blend_state {
    unsigned colormask, blend_enable, rgb_func, alpha_func;
    unsigned rgb_src_factor, rgb_dst_factor, alpha_src_factor, alpha_dst_factor;
};
struct pipe_blend_state {
    unsigned independent_blend_enable : 1;
    unsigned max_rt : 3;
    struct pipe_rt_blend_state rt[8];
};
struct attachment {
    unsigned write_mask, blend_enabled, rgb_op, alpha_op;
    unsigned src_rgb, dst_rgb, src_alpha, dst_alpha;
};
struct desc { unsigned num_rt; struct attachment rt[8]; };
struct render { struct pipe_blend_state blend; struct { unsigned color_writes; } fs; };
static unsigned mtl_blend_factor(unsigned f) { return f; }

static struct render *
setup(struct render *r, const struct desc *desc)
{
    static const unsigned op[] = {0, 1, 2, 3, 4};
    SETUP_BLOCK
    return r;
}

/* Panfrost initializes max_rt + 1 entries. The batch mask further gates
 * each initialized entry on a bound color buffer. */
static unsigned
writers(const struct pipe_blend_state *blend, unsigned bound)
{
    unsigned enabled = 0;
    for (unsigned c = 0; c <= blend->max_rt; ++c)
        if (blend->rt[blend->independent_blend_enable ? c : 0].colormask && (bound & (1u << c)))
            enabled |= 1u << c;
    return enabled;
}

int
main(void)
{
    struct desc d = {.num_rt = 8};
    for (unsigned c = 0; c < 8; ++c)
        d.rt[c].write_mask = 15;
    d.rt[2].write_mask = 8;
    struct render render = {.fs.color_writes = 4};
    setup(&render, &d);
    assert(render.blend.rt[2].colormask == PIPE_MASK_R);
    assert(writers(&render.blend, 0x5) == EXPECTED_RT2);
    assert(writers(&render.blend, 0x7) == EXPECTED_RT2);

    render = (struct render){.fs.color_writes = 1};
    setup(&render, &d);
    assert(writers(&render.blend, 0x7) == 1);

    render = (struct render){.fs.color_writes = 7};
    d.rt[2].write_mask = 0;
    setup(&render, &d);
    assert(writers(&render.blend, 0x7) == EXPECTED_MASKED);
    if (EXPECTED_RT2) {
        render = (struct render){.fs.color_writes = 255};
        d.num_rt = 9;
        setup(&render, &d);
        assert(render.blend.max_rt == 7);
        render = (struct render){.fs.color_writes = 255};
        d.num_rt = 1;
        setup(&render, &d);
        assert(render.blend.max_rt == 0 && writers(&render.blend, 0xff) == 1);
    }
    return 0;
}
"""

with tempfile.TemporaryDirectory() as temp:
    for label, path, rt2, masked in zip(("old", "fixed"), sys.argv[1:], (0, 4), (1, 3), strict=True):
        src = Path(temp) / "test.c"
        exe = Path(temp) / "test"
        src.write_text(harness.replace("SETUP_BLOCK", setup_block(Path(path).read_text()))
                       .replace("EXPECTED_RT2", str(rt2)).replace("EXPECTED_MASKED", str(masked)))
        subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", str(src), "-o", str(exe)], check=True)
        subprocess.run([exe], check=True)
        print(f"PASS {label} blend range: RT2 writer mask {rt2:#x}, RT0 retained, zero write masks respected")

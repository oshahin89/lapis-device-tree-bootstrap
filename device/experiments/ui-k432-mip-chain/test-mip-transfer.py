#!/usr/bin/env python3
"""Check the exact read adapter against a Gallium transfer stub."""
from pathlib import Path
import subprocess
import sys
import tempfile

s = Path(sys.argv[1]).read_text()
begin = s.index("/* CPU transfer of a specific mip")
end = s.index("PUBLIC int\nlapis_gpu_tex_write(", begin)
harness = r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define PUBLIC
#define PIPE_MAP_READ 1
enum pipe_format { PLAIN, BLOCK };
struct resource { unsigned last_level; enum pipe_format format; };
struct lapis_gpu_tex { struct resource *res; unsigned width, height; };
struct lapis_gpu { void *ctx; };
struct pipe_transfer { unsigned stride; };
static unsigned called, unmapped, selected;
static uint8_t mapped[64];
static struct pipe_transfer transfer = {.stride = 16};
static unsigned u_minify(unsigned dim, unsigned level) { return dim >> level ? dim >> level : 1; }
static unsigned util_format_get_blockwidth(enum pipe_format f) { return f == BLOCK ? 4 : 1; }
static unsigned util_format_get_blockheight(enum pipe_format f) { return util_format_get_blockwidth(f); }
static unsigned util_format_get_stride(enum pipe_format f, unsigned w) {
    return f == BLOCK ? ((w + 3) / 4) * 16 : w * 4;
}
static unsigned util_format_get_nblocksy(enum pipe_format f, unsigned h) {
    return f == BLOCK ? (h + 3) / 4 : h;
}
static void lapis_lock(struct lapis_gpu *gpu, const char *name) { (void)gpu; (void)name; }
static void lapis_unlock(struct lapis_gpu *gpu) { (void)gpu; }
static const uint8_t *
pipe_texture_map(void *ctx, struct resource *r, unsigned level, unsigned layer,
                 unsigned mode, unsigned x, unsigned y, unsigned w,
                 unsigned h, struct pipe_transfer **xfer)
{
    (void)ctx; (void)r; (void)x; (void)y; (void)w; (void)h;
    assert(layer == 0 && mode == PIPE_MAP_READ);
    called++;
    selected = level;
    *xfer = &transfer;
    return mapped;
}
static void pipe_texture_unmap(void *ctx, struct pipe_transfer *p) {
    (void)ctx; assert(p == &transfer); unmapped++;
}
IMPL
int main(void)
{
    struct lapis_gpu gpu = {0};
    struct resource r = {.last_level = 2, .format = PLAIN};
    struct lapis_gpu_tex t = {.res = &r, .width = 16, .height = 16};
    uint8_t dst[64];
    memset(mapped, 0x5a, sizeof(mapped));
    memset(dst, 0xa5, sizeof(dst));
    assert(lapis_gpu_tex_read_level(&gpu, &t, 2, 2, 2, 2, 2, dst, 12) == 0);
    assert(selected == 2 && called == 1 && unmapped == 1);
    assert(dst[0] == 0x5a && dst[7] == 0x5a && dst[8] == 0xa5);
    assert(dst[12] == 0x5a && dst[19] == 0x5a && dst[20] == 0xa5);
    assert(lapis_gpu_tex_read_level(&gpu, &t, 3, 0, 0, 1, 1, dst, 16) == -1);
    assert(lapis_gpu_tex_read_level(&gpu, &t, 2, 3, 0, 2, 1, dst, 16) == -1);
    assert(lapis_gpu_tex_read_level(&gpu, &t, 2, 0, 0, 4, 1, dst, 15) == -1);
    assert(lapis_gpu_tex_read_level(&gpu, &t, 0, UINT32_MAX, 0, 2, 1, dst, 16) == -1);
    assert(called == 1);
    assert(lapis_gpu_tex_read(&gpu, &t, 0, 0, 2, 2, dst, 8) == 0);
    assert(selected == 0 && called == 2);
    r.format = BLOCK;
    memset(dst, 0xa5, sizeof(dst));
    assert(lapis_gpu_tex_read_level(&gpu, &t, 1, 0, 0, 4, 8, dst, 20) == 0);
    assert(selected == 1 && called == 3 && unmapped == 3);
    assert(dst[15] == 0x5a && dst[16] == 0xa5 && dst[20] == 0x5a && dst[39] == 0xa5);
    assert(lapis_gpu_tex_read_level(&gpu, &t, 1, 1, 0, 4, 4, dst, 20) == -1);
    puts("PASS exact mip selection, legacy level zero, bounds, padded rows and compressed block rows");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    source = Path(tmp) / "test.c"
    exe = source.with_suffix("")
    source.write_text(harness.replace("IMPL", s[begin:end]))
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", str(source), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)

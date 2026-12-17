"""Compile the real buffer-shadow refresh, replaying CPU writes before commit."""
import os
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
root = here.parents[2]
patch = (here / "live-texture.patch").read_text()
core = (root / "tools/lapis_metal/lapis_hakios_metal.c").read_text()
with tempfile.TemporaryDirectory() as temp:
    p = Path(temp)
    staged = p / "core.c"
    staged.write_text(core)
    subprocess.run(["patch", "--silent", str(staged)], input=patch, text=True, check=True)
    new = staged.read_text()
    ref = new[new.index("static unsigned long long refreshes,"):new.index("/* -[MTLBuffer newTextureWithDescriptor")]
    draw = new[new.index("static int\nrun_draw("):new.index("/* profiling and tiling knobs")]
    assert draw.index("texture_refresh_buffer_input(d->texs[i])") < draw.index("lapis_gpu_pass_begin3(")
    assert "case OP_BLIT:\n\t\t\t\ttexture_refresh_buffer_input(o->ta);" in new
    assert "if (fs_textures[i]->backing_surface)\n\t\t\t\ttexture_refresh" in new
    assert "if (cb->vtex[i]->backing_surface)\n\t\t\t\ttexture_refresh" in new
    pre = r"""
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
struct buffer { uint8_t *map; };
struct device { void *gpu; };
typedef struct {
    struct buffer *backing;
    void *backing_surface;
    struct device *device;
    uint8_t *t, *backing_copy;
    size_t backing_offset, backing_row, backing_size;
    unsigned width,height,bpp;
    uint32_t backing_seed;
} hakios_metal_texture;
static unsigned writes, surface_access;
static int64_t now_ns(void) { return 10; }
static const char *getprogname(void) { return "test-live-texture"; }
static uint32_t IOSurfaceGetSeed(void *s) { assert(s); ++surface_access; return 1; }
enum { kIOSurfaceLockReadOnly = 1 };
static int IOSurfaceLock(void *p, unsigned o, void *s) { (void)p;(void)o;(void)s;return 1; }
static int IOSurfaceUnlock(void *p, unsigned o, void *s) { return IOSurfaceLock(p,o,s); }
static const void *IOSurfaceGetBaseAddress(void *p) { return p; }
static size_t IOSurfaceGetBytesPerRow(void *p) { return p ? 4 : 0; }
static int lapis_gpu_tex_write(void *gpu, uint8_t *t, unsigned x, unsigned y,
    unsigned w, unsigned h, const void *src, size_t stride) {
    (void)gpu;
    assert(!x && !y && w == 2 && h == 2);
    for (unsigned row=0;row<h;++row)
        memcpy(t+8*row, (const uint8_t *)src+row*stride, 8);
    writes++;
    return 0;
}
"""
    post = r"""
int main(void) {
    uint8_t cpu[28], gpu[16];
    memset(cpu, 0x31, sizeof cpu);
    struct buffer b={cpu};
    struct device d={0};
    hakios_metal_texture t={.backing=&b,.device=&d,.t=gpu,.width=2,.height=2,.bpp=4,.backing_row=12,.backing_offset=4};
    /* Original: upload at encode, then write CPU bytes, then draw old data. */
    texture_refresh(&t,NULL);
    memset(cpu+4,0x96,8);
    memset(cpu+16,0x96,8);
    for(unsigned i=0;i<16;++i) assert(gpu[i]==0x31);
    /* Fixed: run the helper immediately before submitting the read. */
    texture_refresh_buffer_input(&t);
    for(unsigned i=0;i<16;++i) assert(gpu[i]==0x96);
    texture_refresh_buffer_input(&t);
    assert(writes==2); /* no extra upload when unchanged */
    texture_refresh_buffer_input(NULL);
    hakios_metal_texture separate={.backing_surface=&d};
    texture_refresh_buffer_input(&separate);
    assert(writes==2 && !surface_access);
    free(t.backing_copy);
    puts("PASS: late CPU writes reach the draw/blit input at submission; unchanged and IOSurface inputs unaffected");
}
"""
    src = p / "test.c"
    src.write_text(pre + ref + post)
    exe = p / "test"
    subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                    str(src), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)

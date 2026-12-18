#!/usr/bin/env python3
"""Verify K446 selects the exact XR producer chain and rejects unrelated chains."""
import subprocess
import sys
import tempfile
from pathlib import Path

source = Path(sys.argv[1]).read_text()
start = source.index('static uint64_t k445_commit;')
end = source.index('static void\nk445_texture(', start)
fixture = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define OP_DRAW 3
#define OP_BLIT 4
#define OP_MIPMAPS 5
static bool content_test;
static uint64_t content_commit=127030073;
typedef struct texture {
    void *t; unsigned format,surface,k445_base_level,k445_base_layer;
    struct texture *view_parent;
} hakios_metal_texture;
struct draw { hakios_metal_texture *target,*more[7],*texs[62]; unsigned levels[8]; const char *render; };
struct op { unsigned kind; const struct draw *draw; hakios_metal_texture *ta,*tb; unsigned rect[8]; };
typedef struct { unsigned num_ops; struct op *ops; } hakios_metal_cb;
static const void *lapis_content_resource(void *t) { return t; }
static void lapis_gpu_render_describe(const char *s,char *name,size_t n) { snprintf(name,n,"%s",s); }
'''
scenario = r'''
int main(void) {
    int resource=0,dependency=0,other=0,xr=0;
    hakios_metal_texture blur={.t=&resource,.format=115}, input={.t=&dependency,.format=115};
    hakios_metal_texture unrelated={.t=&other,.format=115}, surface={.t=&xr,.format=552,.surface=4};
    hakios_metal_texture view={.t=&resource,.format=115,.k445_base_level=1,.view_parent=&blur};
    struct draw draws[25]={0}; struct op ops[25]={0};
    for (unsigned i=0;i<25;i++) { draws[i].target=&unrelated; draws[i].render="other"; ops[i].kind=OP_DRAW; ops[i].draw=&draws[i]; }
    draws[5].target=&input; draws[6].target=&input;
    draws[5].texs[34]=&surface; draws[6].texs[34]=&surface;
    draws[5].render="VfxU10Xh(37)+TimgA2Xhfcu_Isrc(21)";
    draws[6].render="VfxU10Xh(37)+TimgA2Xhfcu_Isrc(21)";
    draws[14].target=&blur; draws[14].texs[34]=&input;
    draws[15].target=&view;
    draws[16].target=&blur; draws[16].texs[34]=&blur; draws[16].levels[0]=1;
    draws[16].render="+variable_blur_downsample_frag_lph(";
    draws[21].target=&surface; draws[21].texs[34]=&blur;
    draws[22].target=&surface; draws[22].texs[33]=&blur; draws[22].render="completely different shader";
    hakios_metal_cb cb={25,ops};
    assert(!k445_writes(&ops[15],&resource,true));
    assert(k445_writes(&ops[15],&resource,false));
    k445_plan(&cb);
    assert(k445_commit==content_commit && k445_producer==14 && k445_blur==16 && k445_xr==21 && k445_last_xr==22);
    assert(k445_dependency[5] && k445_dependency[6] && k445_dependency[14]);
    assert(!k445_dependency[4] && !k445_dependency[15]);
    k445_commit=0;
    memset(k445_trace,0,sizeof(k445_trace));
    memset(k445_dependency,0,sizeof(k445_dependency));
    draws[5].render="other"; draws[6].render="other";
    k445_plan(&cb);
    assert(k445_commit==0);
    puts("PASS exact XR input family, absolute mip0 writer, candidate graph and missing-producer rejection");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / 'focus.c'
    path.write_text(fixture+source[start:end]+scenario)
    exe = Path(tmp) / 'focus'
    subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-Wno-parentheses',str(path),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)

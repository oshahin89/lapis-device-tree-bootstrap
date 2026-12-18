#!/usr/bin/env python3
"""Exercise actual Active chain selector and full bounded readback on mock resources."""
from pathlib import Path
from runpy import run_path
import subprocess
import tempfile

HERE=Path(__file__).resolve().parent
harness=r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>
enum {OP_DRAW=1,OP_BLIT=2,OP_MIPMAPS=3};
struct device {void *gpu;};
typedef struct {void *t;struct device *device;unsigned width,height,levels,bpp,format,k445_base_level,k445_base_layer,surface;} hakios_metal_texture;
typedef struct {void *map;uint64_t length;} hakios_metal_buffer;
struct draw_args {unsigned count,index_size,instances,start;int base_vertex;uint64_t ioff,voffs[31],foffs[31];};
struct draw {
    hakios_metal_texture *target,*more[7],*texs[62];unsigned levels[8],scissor[4];
    double viewport[6];bool has_scissor,has_viewport;
    struct draw_args args;hakios_metal_buffer *bufs[63];
};
struct op {struct draw *draw;const char *name;unsigned kind,rect[8];hakios_metal_texture *ta,*tb;};
typedef struct {unsigned num_ops;uint64_t target_commit_us;struct op *ops;} hakios_metal_cb;
static bool k448_mark[256];
static uint64_t content_commit;
static unsigned transfers;
static void *k445_res(const hakios_metal_texture *t){return t?t->t:NULL;}
static void k445_name(const struct op *o,char *name){snprintf(name,128,"%s",o->name);}
static void k445_texture(const hakios_metal_texture *t,unsigned op,const char *r,unsigned slot,unsigned level){(void)t;(void)op;(void)r;(void)slot;(void)level;}
static unsigned lapis_gpu_submits(void){return transfers;}
static uint64_t now_ns(void){return transfers*1000;}
static int lapis_gpu_tex_read_level(void *gpu,void *t,unsigned level,unsigned x,unsigned y,unsigned w,unsigned h,void *dest,size_t pitch){
    (void)gpu;(void)t;(void)level;(void)x;(void)y;
    ++transfers;
    for(unsigned j=0;j<h;j++)memset((char*)dest+j*pitch,0,w*8);
    return 0;
}
'''
main=r'''
int main(void){
    struct device dev={0};
    hakios_metal_texture xr={(void*)1,&dev,1242,2688,1,8,552,0,0,1},
        big={(void*)2,&dev,1261,2707,1,8,115,0,0,0},
        small={(void*)3,&dev,64,192,1,8,115,0,0,0},
        chain={(void*)4,&dev,128,320,6,8,115,0,0,0};
    struct draw draws[10]={0};struct op ops[10]={0};
    for(unsigned i=0;i<10;i++){ops[i].draw=&draws[i];ops[i].kind=OP_DRAW;draws[i].target=&chain;}
    ops[0].name=ops[1].name=ops[2].name="VfxU10Xh(37)+TimgA2Xhfcu_Isrc(21)";
    draws[0].target=&big;draws[0].args.count=6;
    draws[0].texs[34]=draws[1].texs[34]=draws[2].texs[34]=&xr;
    draws[1].target=draws[2].target=&small;
    ops[3].name="VfxU10Xh(37)+TimgA2Xhfcu_IsrcCcl(26)";draws[3].texs[34]=&small;
    for(unsigned i=4;i<=8;i++){ops[i].name="variable_blur_downsample";draws[i].levels[0]=i-3;draws[i].texs[34]=&chain;}
    ops[9].name="glass_background";draws[9].target=&xr;draws[9].texs[34]=&chain;
    draws[9].has_scissor=true;draws[9].scissor[2]=64;draws[9].scissor[3]=192;
    hakios_metal_cb cb={10,1234,ops};struct k450_chain found={0};
    assert(k450_find_chain(&cb,&found));
    assert(found.major==0&&found.small[0]==1&&found.small[1]==2&&found.ccl==3&&found.nmips==5&&found.glass==9);
    hakios_metal_texture wrong=small;wrong.k445_base_layer=1;draws[2].target=&wrong;
    assert(!k450_find_chain(&cb,&found));draws[2].target=&small;
    content_commit=cb.target_commit_us;k450_prepare_chain(&cb,1);
    assert(k450_chain_done&&k448_mark[0]&&k448_mark[9]);
    for(unsigned i=1;i<10;i++){k450_active_before(&draws[i],i);k450_active_after(&draws[i],i,15,1);}
    assert(k450_dump_count[0]==4&&k450_dump_count[1]==1&&k450_dump_count[2]==5&&k450_dump_count[3]==6&&k450_dump_count[4]==2);
    assert(k450_active_errors==0&&k450_active_bits==31);
    /* A synthetic exact quad and normalized coordinates for the actual
     * probe constructor. No live shader binaries used. */
    float vertices[4][12]={{-1,1,0,1,0,0},{1,1,0,1,1242,0},{1,-1,0,1,1242,2688},{-1,-1,0,1,0,2688}};
    float m[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},t[4]={1.f/1242,1.f/2688,0,0};
    uint16_t idx[6]={0,1,2,2,3,0};
    hakios_metal_buffer ib={idx,sizeof(idx)},vb={vertices,sizeof(vertices)},mb={m,sizeof(m)},tb={t,sizeof(t)};
    struct draw *d=&draws[0];d->args.index_size=2;d->has_viewport=true;d->has_scissor=true;
    d->viewport[2]=1261;d->viewport[3]=2707;d->scissor[2]=1261;d->scissor[3]=2707;
    d->bufs[62]=&ib;d->bufs[1]=&vb;d->bufs[2]=&mb;d->bufs[3]=&tb;
    assert(k450_prepare_probes(d,0)&&k450_probe_count==3);
    assert(k450_probes[0].covered&&k450_probes[1].covered&&k450_probes[2].covered);
    k450_probe_pixels(d,0,"BEFORE");k450_probe_pixels(d,0,"AFTER");
    puts("PASS actual active selector, bounded full small texture and probe geometry");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)/"active.c";exe=Path(tmp)/"active"
    p.write_text(harness+(HERE/"live-active.h").read_text()+main)
    subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror","-Wno-unused-function",str(p),"-lz","-lm","-o",str(exe)],check=True)
    log=subprocess.check_output([exe],text=True,stderr=subprocess.STDOUT)
    a=run_path(str(HERE/"audit-k450.py"))
    records,valid=a["read_payloads"](log)
    assert len(records)==len(valid)==18
    for op,role in ((1,"small-before"),(1,"small-after-first"),(2,"small-after-last"),(3,"small-consumed")):
        assert len(valid[1234,op,role])==64*192*8
    assert len(valid[1234,3,"ccl-output"])==128*320*8
    print(log.splitlines()[-1])
    print("PASS all 18 mock payloads, no dropped small intermediate bytes")

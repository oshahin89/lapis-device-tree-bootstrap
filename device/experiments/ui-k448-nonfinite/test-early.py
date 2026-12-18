#!/usr/bin/env python3
"""Exercise the real early selector/ledger on a synthetic graph."""
from pathlib import Path
import subprocess
import tempfile

s=Path(__file__).with_name("early.h").read_text()
selector=s[:s.index("extern unsigned lapis_k448_rt_mask")]
after=s[s.index("static void k448_after("):s.index("static void k448_last_writer")]
fixture=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#define OP_DRAW 3
#define OP_CLEAR 4
#define OP_BLIT 5
#define OP_MIPMAPS 6
typedef struct tex {
    unsigned surface,format,width,height,k445_base_level,k445_base_layer;
    void *res;
} hakios_metal_texture;
struct draw {hakios_metal_texture *target,*more[7],*texs[62];unsigned clear,dontcare_store,levels[8];void *render;};
struct op {unsigned kind;struct draw *draw;hakios_metal_texture *ta,*tb;unsigned rect[8];};
typedef struct {unsigned num_ops;struct op *ops;bool failed;uint64_t target_commit_us,xr_generation;} hakios_metal_cb;
static uint64_t content_commit=69000000;
static char handoff_role='B';
static const void *k445_res(const hakios_metal_texture*t){return t?t->res:NULL;}
static bool k445_reads(const struct op*o,const void*r){
    if(!r)return false;
    if(o->kind==OP_BLIT||o->kind==OP_MIPMAPS)return k445_res(o->ta)==r;
    if(o->draw)for(unsigned i=0;i<62;++i)if(k445_res(o->draw->texs[i])==r)return true;
    return false;
}
static unsigned lapis_k448_rt_mask(void*r,unsigned i){(void)i;return r?15:0;}
static unsigned lapis_gpu_submits(void){return 11;}
static void k445_texture(const hakios_metal_texture*t,unsigned op,const char*role,unsigned slot,unsigned level)
{(void)t;(void)op;(void)role;(void)slot;(void)level;}
'''
scenario=r'''
int main(void){
    int a=0,b=0,c=0;
    hakios_metal_texture xr1={1,552,1242,2688,0,0,&a},xr3={3,552,1242,2688,0,0,&b},input={0,115,640,320,0,0,&c};
    struct draw d[3]={{.target=&input,.render=&c},{.target=&xr1,.render=&a},{.target=&xr1,.render=&a}};
    d[1].texs[34]=&input;
    struct op ops[3]={{OP_DRAW,&d[0]},{OP_DRAW,&d[1]},{OP_DRAW,&d[2]}};
    hakios_metal_cb cb={3,ops,false,69000000,1};
    assert(k448_choose(&cb,69000000)==1);
    assert(k448_choose(&cb,70000000)==1);
    assert(k448_choose(&cb,71000000)==0);
    d[1].target=&xr3;d[2].target=&xr3;
    assert(k448_choose(&cb,71000000)==3);
    d[1].target=&xr1;d[2].target=&xr1;
    assert(k448_choose(&cb,73000000)==1);
    assert(k448_choose(&cb,74000000)==0);
    assert(k448_choose(&cb,80000000)==1);
    k448_plan(&cb,1);
    assert(k448_mark[0]&&k448_mark[1]&&k448_mark[2]);
    k448_after(&cb,&ops[1],1,10);
    assert(k448_ledger[0].sid==1&&k448_ledger[0].op==1&&k448_ledger[0].mask==15);
    d[2].dontcare_store=1;
    k448_after(&cb,&ops[2],2,11);
    assert(k448_ledger[0].op==1);
    d[2].dontcare_store=0;d[2].render=NULL;
    k448_after(&cb,&ops[2],2,11);
    assert(k448_ledger[0].op==1);
    d[2].clear=1;ops[2].kind=OP_CLEAR;
    k448_after(&cb,&ops[2],2,11);
    assert(k448_ledger[0].op==2&&k448_ledger[0].clear==1);
    cb.failed=true;d[1].target=&xr3;
    k448_after(&cb,&ops[1],1,11);assert(k448_ledger[1].sid==0);
    puts("PASS phase budgets per SID, upstream dependency, Load/Store mask, clear candidate, failed op exclusion");
}
'''
with tempfile.TemporaryDirectory() as t:
    f=Path(t)/"test.c";f.write_text(fixture+selector+after+scenario)
    exe=Path(t)/"test"
    subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Wno-missing-field-initializers",str(f),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)

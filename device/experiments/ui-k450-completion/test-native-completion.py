#!/usr/bin/env python3
"""Compile and exercise the actual staged kernel completion/wait functions."""
from pathlib import Path
from runpy import run_path
import subprocess
import tempfile

here=Path(__file__).resolve().parent
stage=run_path(str(here/"stage-kernel.py"))["stage"]
source=stage(Path("artifacts/.gpu-k449-allocator.J2L2bB/lapis_gpu.c").read_text())
body=source[source.index("#define LG_FLUSH_CLEAN_INV"):source.index("\nint\nlapis_gpu_group_fatal")]
prefix=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <pthread.h>
#define GPU_INT_CLEAR 1
#define GPU_CMD 2
#define GPU_INT_RAWSTAT 3
static uint32_t syncs[8];
static struct { uint32_t *sync; } lg_groups[8];
static struct { unsigned active,fatal; } lg_slots[8];
static pthread_mutex_t lg_mtx=PTHREAD_MUTEX_INITIALIZER;
static unsigned confirmed_irq=1;
static uint64_t ticks;
static unsigned long long lg_now_us(void){return __atomic_add_fetch(&ticks,1,__ATOMIC_RELAXED);}
static void gw(unsigned reg,unsigned value){(void)reg;(void)value;}
static uint32_t g(unsigned reg){(void)reg;return confirmed_irq?(1u<<17):0;}
static void delay(unsigned d){__atomic_add_fetch(&ticks,d,__ATOMIC_RELAXED);}
static void lg_sleep_ms(unsigned d){delay(1000*d);}
static void lg_service_locked(void){}
static void lck_mtx_lock(pthread_mutex_t *m){pthread_mutex_lock(m);}
static void lck_mtx_unlock(pthread_mutex_t *m){pthread_mutex_unlock(m);}
'''
main=r'''
static void setup(int n,uint32_t seq){
    lg_groups[n].sync=&syncs[n];syncs[n]=seq;
    lg_slots[n].active=1;lg_slots[n].fatal=0;k450_group_start(n);
}
static void *thread_wait(void *arg){
    int n=(int)(uintptr_t)arg;
    assert(lapis_gpu_group_wait(n,2,1000)==0);return NULL;
}
int main(void){
    setup(1,2);
    assert(lapis_gpu_group_wait(1,2,100)==0);
    assert(k450_confirmed==1&&lg_cleaned_seq[1]==2);
    uint32_t first=k450_cleaned_incarnation[1];
    lg_slots[1].active=0;setup(1,2);
    assert(lapis_gpu_group_wait(1,2,100)==0);
    assert(k450_cross_skip==1&&k450_cleaned_incarnation[1]==first);
    syncs[1]=3;confirmed_irq=0;
    assert(lapis_gpu_group_wait(1,3,100)==0);
    assert(k450_unconfirmed==1&&lg_cleaned_seq[1]==3);
    confirmed_irq=1;
    syncs[1]=0;lg_slots[1].fatal=1;
    assert(lapis_gpu_group_wait(1,1,100)==-2);
    lg_slots[1].fatal=0;
    assert(lapis_gpu_group_wait(1,1,100)==-1);
    lg_slots[1].active=0;
    assert(lapis_gpu_group_wait(1,1,100)==-3);
    setup(1,0);lg_cleaned_seq[1]=UINT32_MAX;
    assert(lapis_gpu_group_wait(1,0,100)==0&&lg_cleaned_seq[1]==0);
    setup(2,2);setup(3,2);
    pthread_t a,b;
    assert(!pthread_create(&a,NULL,thread_wait,(void*)2));
    assert(!pthread_create(&b,NULL,thread_wait,(void*)3));
    pthread_join(a,NULL);pthread_join(b,NULL);
    assert(lg_cleaned_seq[2]==2&&lg_cleaned_seq[3]==2);
    assert(k450_wait_errors==3&&k450_confirmed==4&&k450_unconfirmed==1);
    puts("PASS actual staged functions: reincarnation equal seq, unconfirmed clean, fatal, timeout, wrap, concurrent groups");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)/"test.c"
    path.write_text(prefix+(here/"completion-witness.h").read_text()+body+main)
    exe=Path(tmp)/"test"
    subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror","-Wno-unused-variable","-pthread",str(path),"-o",str(exe)],check=True)
    subprocess.run([exe],check=True)

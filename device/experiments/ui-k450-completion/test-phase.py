#!/usr/bin/env python3
"""Exercise the actual bounded phase counter and nonblocking drop path."""
from pathlib import Path
import subprocess
import tempfile
here=Path(__file__).resolve().parent
prefix=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <pthread.h>
#include <stddef.h>
static int sysctlbyname(const char *k,void *v,size_t *n,void *p,size_t l){
    (void)k;(void)p;(void)l;assert(*n==sizeof(int));*(int*)v=1;return 0;
}
'''
main=r'''
int main(void){
    k450_phase_observe(0,1,10,1,1,1,0x12345678);
    k450_phase_observe(0,1,20,2,2,2,0x12345678);
    k450_phase_observe(0,4,30,2,2,3,0x87654321);
    assert(k450_phase_records[0].samples==3&&k450_phase_records[0].matched==2);
    assert(k450_phase_records[0].stable==1&&k450_phase_records[0].first_stale==20);
    pthread_mutex_lock(&k450_phase_lock);
    k450_phase_observe(1,1,40,3,3,3,0x12345678);
    pthread_mutex_unlock(&k450_phase_lock);
    assert(k450_phase_dropped==1&&k450_phase_records[1].samples==0);
    k450_phase_observe(5,4,100,4,4,4,0x87654321);
    assert(k450_phase_high==5&&k450_phase_records[5].samples==1);
    k450_phase_observe(6,1,120,5,5,5,0);
    puts("PASS six relative phase witnesses, first incident and nonblocking drop accounting");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)/"test.c";exe=Path(tmp)/"test"
    path.write_text(prefix+(here/"live-phase.h").read_text()+main)
    subprocess.run(["cc","-std=c11","-pthread","-Wall","-Wextra","-Werror",str(path),"-o",str(exe)],check=True)
    lines=subprocess.check_output([exe],stderr=subprocess.STDOUT,text=True).splitlines()
    assert all(len(line.split(" ",2)[2])<=119 for line in lines if line.startswith("K439R "))
    print(lines[-1])

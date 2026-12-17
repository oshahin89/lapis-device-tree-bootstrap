#!/usr/bin/env python3
"""Exercise the exact k226 wait state machine with a fake condvar/clock."""
from pathlib import Path
import subprocess
import sys
import tempfile

src = Path(sys.argv[1]).read_text()
start = src.index("enum spec_outcome {")
end = src.index("static void\nsay_spec_wait(", start)
helper = src[start:end]
pre = r'''
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
struct lapis_gpu_render { int id; };
typedef struct {
    int lock, spec_changed;
    unsigned gen, num_specs, spec_len;
    struct { uint8_t key[256]; struct lapis_gpu_render *render; } specs[2];
} hakios_metal_program;
static hakios_metal_program p;
static struct lapis_gpu_render ready;
static int calls, scenario;
static int64_t now;
static int64_t now_ns(void) { return now; }
static int pthread_cond_timedwait_relative_np(int *cond, int *lock, struct timespec *t) {
    assert(cond == &p.spec_changed && lock == &p.lock);
    assert(t->tv_sec >= 0 && t->tv_nsec >= 0 && t->tv_nsec < 1000000000LL);
    const int64_t wait_ns = (int64_t)t->tv_sec * 1000000000LL + t->tv_nsec;
    assert(wait_ns > 0);
    calls++;
    switch (scenario) {
    case 1: p.specs[0].render = &ready; return 0;
    case 2: p.gen++; p.specs[0].render = &ready; return 0;
    case 3: p.num_specs = 0; return 0;
    case 4: now += wait_ns / 2 + 1; return 0; /* spurious wake */
    case 5: return EINVAL;
    case 6: p.specs[1] = p.specs[0]; p.specs[1].render = &ready;
            p.specs[0].key[0] = 2; p.num_specs = 2; return 0;
    default: now += wait_ns; return ETIMEDOUT;
    }
}
'''
post = r'''
static void run(int mode, enum spec_outcome expected, int64_t deadline, int expected_calls) {
    uint8_t key[1] = {9};
    memset(&p, 0, sizeof p);
    p.gen = 1; p.num_specs = 1; p.spec_len = 1; p.specs[0].key[0] = key[0];
    now = 0; calls = 0; scenario = mode;
    enum spec_outcome actual;
    struct lapis_gpu_render *r = spec_wait_locked(&p, key, 1, deadline, &actual);
    assert(expected == actual);
    assert(r == (expected == SPEC_READY ? &ready : NULL));
    if (expected_calls >= 0) assert(calls == expected_calls);
    assert(now <= deadline);
}
int main(void) {
    run(1, SPEC_READY, SPEC_BUDGET_NS, 1);
    run(2, SPEC_DIRTY, SPEC_BUDGET_NS, 1);
    run(3, SPEC_MISSING, SPEC_BUDGET_NS, 1);
    run(4, SPEC_TIMEOUT, SPEC_BUDGET_NS, -1);
    run(5, SPEC_WAIT_ERROR, SPEC_BUDGET_NS, 1);
    run(6, SPEC_READY, SPEC_BUDGET_NS, 1); /* key moves while unlocked */
    run(0, SPEC_TIMEOUT, SPEC_BUDGET_NS, 1);
    run(0, SPEC_TIMEOUT, 0, 0);
    puts("exact wait helper: ready, generation change, missing, spurious, error, moved key, timeout, exhausted budget");
}
'''
with tempfile.TemporaryDirectory() as temp:
    source, binary = Path(temp) / "test.c", Path(temp) / "test"
    source.write_text(pre + helper + post)
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)

#!/usr/bin/env python3
"""Host-only regression witness for the current shim's wait behavior.

Compiles the exact production wait functions with a fake clock and a fake
kernel reply. No device, OS image, GPU commands or firmware required.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
src = (root / "tools/mesa/lapis-drm/lapis_drm.c").read_text()
def section(start, end):
    return src[src.index(start):src.index(end, src.index(start))]

clock_and_kernel = r'''
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#define LAPIS_WAIT 114
#define DRM_SYNCOBJ_WAIT_FLAGS_WAIT_ALL 1
#define DRM_SYNCOBJ_WAIT_FLAGS_WAIT_FOR_SUBMIT 2
#define DRM_SYNCOBJ_WAIT_FLAGS_WAIT_AVAILABLE 4
struct lapis_wait { uint32_t group_handle, seq; int64_t timeout_ns; };
static int64_t clock_ns;
static int reply, calls;
static int64_t now_ns(void) { return clock_ns; }
static int call(unsigned nr, void *data, size_t size) {
    struct lapis_wait *w = data;
    assert(nr == LAPIS_WAIT && size == sizeof(*w) && w->seq == 1);
    ++calls;
    // Model fast terminal replies and a true wait that consumes its budget.
    clock_ns += reply == ETIMEDOUT && w->timeout_ns > 0 ? w->timeout_ns : 1;
    return reply;
}
static void sync_after_wait(void) {}
static void probe_count(int outcome) { (void)outcome; }
'''
tests = r'''
static int run_wait(int kernel_reply, int64_t budget) {
    uint32_t handle = 1;
    uint64_t point = 2;
    syncobjs[1] = (struct syncobj){ .used = true, .reached = 1, .pending = 1 };
    syncobjs[1].on_the_way[0].point = point;
    syncobjs[1].on_the_way[0].fence = (struct fence){ 1, 1 };
    known_done[1] = 0;
    clock_ns = calls = 0;
    reply = kernel_reply;
    return timeline_wait(0, &handle, &point, 1, budget, 1, NULL);
}
int main(void) {
    int r = run_wait(0, 100);
    assert(r == 0 && syncobjs[1].reached == 2 && calls == 1);
    puts("success: advances point");
    r = run_wait(ETIMEDOUT, 100);
    assert(r == -ETIME && syncobjs[1].reached == 1 && calls <= 4);
    puts("busy: returns on deadline");
    r = run_wait(EIO, 100);
    assert(r == -ETIME && syncobjs[1].reached == 1 && calls >= 100);
    printf("fatal: incorrectly reported as a timeout after %d calls\n", calls);
    r = run_wait(EIO, 200);
    assert(r == -ETIME && syncobjs[1].reached == 1 && calls >= 200);
    printf("fatal: larger wait budget increased retries to %d; no terminal exit\n", calls);
    return 0;
}
'''

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    c = path / "wait.c"
    c.write_text(clock_and_kernel
                 + section("static uint32_t known_done", "/* after a wait:")
                 + section("#define SYNCOBJS", "static void\nsyncobj_add")
                 + section("static int\ntimeline_wait(", "int\ndrmSyncobjWait(")
                 + tests)
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-pthread",
                    str(c), "-o", str(path / "wait")], check=True)
    subprocess.run([str(path / "wait")], check=True)

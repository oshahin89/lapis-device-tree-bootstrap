"""Host regression for the actual cache-key implementation, with recorded hash inputs."""
import os
from pathlib import Path
import subprocess
import tempfile

patch = Path("tools/mesa/patches26/0001-lapis-panfrost-gallium-ios.patch").read_text()
added = "\n".join(x[1:] for x in patch.splitlines() if x.startswith("+") and not x.startswith("+++"))
code = added[added.index("#if HAVE_BUILD_ID\nstatic pthread_once_t spec_build_once"):added.index("\nstatic void\nspec_path")]
pre = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#define LAPIS_SPEC_VER 2
enum { MESA_SHADER_VERTEX, MESA_SHADER_FRAGMENT };
typedef unsigned mesa_shader_stage;
typedef unsigned char blake3_hash[256];
struct mesa_blake3 { size_t n; unsigned char b[256]; };
static void _mesa_blake3_init(struct mesa_blake3 *c) { memset(c, 0, sizeof(*c)); }
static void _mesa_blake3_update(struct mesa_blake3 *c, const void *p, size_t n) {
  assert(c->n+n<=sizeof c->b); memcpy(c->b+c->n,p,n); c->n+=n;
}
static void _mesa_blake3_final(struct mesa_blake3 *c, blake3_hash h) { memcpy(h,c->b,256); }
struct build_id_note { unsigned n; unsigned char bytes[16]; };
static struct build_id_note note = {16, {0x23}};
static bool missing;
const struct build_id_note *build_id_find_nhdr_for_addr(const void *p) { assert(p); return missing ? NULL : &note; }
unsigned build_id_length(const struct build_id_note *b) { return b->n; }
const unsigned char *build_id_data(const struct build_id_note *b) { return b->bytes; }
struct lapis_gpu_constant { int index; uint64_t bits; const char *name; };
struct lapis_gpu_render_desc {
   const struct lapis_gpu_constant *vs_consts, *fs_consts;
   unsigned num_vs_consts, num_fs_consts, num_rt, rt_format[8];
   struct { unsigned blend_enabled, src_rgb; } rt[8];
};
struct lapis_known { unsigned binding; const uint8_t *bytes, *mask; size_t len; };
"""
main = r"""
int main(int argc, char **argv) {
  assert(argc==2);
  char mode=argv[1][0]; missing=mode=='m';
  if (mode=='z') note.n=0;
  if (mode=='b') note.bytes[0]=0x56;
  blake3_hash h={0}, same={0}, other={0};
  const char source[]="testAIR";
  const struct lapis_gpu_constant c = { 3, 0x512, "function_constant" };
  const struct lapis_gpu_render_desc desc = {.fs_consts=&c, .num_fs_consts=1, .num_rt=1, .rt_format={552}};
  bool ok=spec_key(h,MESA_SHADER_FRAGMENT,source,sizeof source,&desc,NULL);
  assert(ok==(HAVE_BUILD_ID && mode!='m' && mode!='z'));
  if (!ok) {
    assert(!memcmp(h,same,sizeof h)); puts("missing build ID -> cache bypass"); return 0;
  }
  assert(spec_key(same,MESA_SHADER_FRAGMENT,source,sizeof source,&desc,NULL));
  assert(!memcmp(h,same,sizeof h));
  assert(spec_key(other,MESA_SHADER_VERTEX,source,sizeof source,&desc,NULL));
  assert(memcmp(h,other,sizeof h));
  for (unsigned i=0;i<sizeof h;i++) printf("%02x",h[i]);
  puts("");
}
"""
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    src = root / "test.c"
    src.write_text(pre + code + main)
    def compile_(enabled):
        exe = root / f"test-{enabled}"
        subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-pthread", f"-DHAVE_BUILD_ID={enabled}", str(src), "-o", str(exe)], check=True)
        return exe
    def run(exe, mode):
        return subprocess.check_output([str(exe), mode], text=True)
    exe = compile_(1)
    assert run(exe, "a") != run(exe, "b")
    for mode in ("m", "z"):
        assert "cache bypass" in run(exe, mode)
    assert "cache bypass" in run(compile_(0), "a")
print("PASS: same build stable; changed build cannot reuse key; absent build ID bypasses persistent cache")

"""Compile the production predicate and verify scoped lock entry behavior."""
from pathlib import Path
import re
import subprocess
import tempfile

patch = Path(__file__).with_name("iosurface-cpu-read.patch").read_text()
added = "\n".join(line[1:] for line in patch.splitlines() if line.startswith("+") and not line.startswith("+++"))
policy = re.search(r"static bool\nlapisSurfaceCPUReadSync\([^}]+\}", added).group()
assert "gSurfaceTable[sid] == surface" in added
assert "gLapisImported[sid] = false;" in added and "gLapisImported[s->sid] = false;" in added
assert "surfaceMemoryWriteBack(readSurface->kpixels, readSurface->info.allocSize);" in added
assert "readSurface->retain();" in added and "readSurface->release();" in added
assert "lapis_gpu_group_wait" not in added and "flush_dcache_all" not in added
with tempfile.TemporaryDirectory() as temp:
    p = Path(temp)
    p.joinpath("lock.c").write_text(
        "#include <assert.h>\n#include <stdbool.h>\n"
        "#define kSurfaceLockReadOnly 1u\n#define kSurfaceLockAvoidSync 2u\n"
        + policy + r"""
int main(void) {
  assert(lapisSurfaceCPUReadSync(true, 1, true));    /* GPU-imported read */
  assert(!lapisSurfaceCPUReadSync(true, 3, true));  /* AvoidSync */
  assert(!lapisSurfaceCPUReadSync(true, 0, true));  /* Write lock */
  assert(!lapisSurfaceCPUReadSync(true, 2, true));  /* Write with AvoidSync */
  assert(!lapisSurfaceCPUReadSync(false, 1, true)); /* Read unlock */
  assert(!lapisSurfaceCPUReadSync(true, 1, false)); /* CPU-only surface */
  return 0;
}
"""
    )
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "lock.c", "-o", "lock"], cwd=p, check=True)
    subprocess.run(["./lock"], cwd=p, check=True)
print("PASS: normal GPU-imported read entry only; CPU paths, unlock and AvoidSync unchanged")

"""With a deferred Metal buffer write, the original optimizer can erase a valid draw."""
from pathlib import Path
import re
import subprocess
import tempfile

d = Path(__file__).resolve().parent
root = d.parents[2]
plugin = root / "reference/hakios-xnu-kernel/components/metal/plugin/plugin"
patch = (d / "coverage-binding.patch").read_text()
added = "\n".join(l[1:] for l in patch.splitlines() if l.startswith("+") and not l.startswith("+++"))
guard = re.search(r"static bool\nhm_path_snapshot_ok\(.*?\n\}", added, re.S).group()
assert "ca_paths_fill(&_mask);" in added
assert "_vsSnapshots = snapshots;" in added
assert "_vsSnapshots &= ~(1u << index);" in added
source = '#include <assert.h>\n#include <stdbool.h>\n#include <stdio.h>\n#include "ca_paths.h"\n' + guard + r"""
static void full_if_unstable(struct ca_paths_map *map, unsigned role, unsigned mask)
{
    if (!hm_path_snapshot_ok(role, mask))
        ca_paths_fill(map);
}
int main(void)
{
    enum { xy = (1u << 1) | (1u << 2), padding = (1u << 5) };
    assert(hm_path_snapshot_ok(CA_PATH_BLIT, xy));
    assert(hm_path_snapshot_ok(CA_PATH_CLEAR, xy));
    assert(hm_path_snapshot_ok(CA_PATH_RECT, xy | padding));
    assert(hm_path_snapshot_ok(CA_PATH_CUBIC, xy | padding));
    assert(!hm_path_snapshot_ok(CA_PATH_RECT, xy));
    assert(!hm_path_snapshot_ok(CA_PATH_CUBIC, xy));
    assert(!hm_path_snapshot_ok(CA_PATH_BLIT, 0));
    assert(!hm_path_snapshot_ok(CA_PATH_BLIT, 1u << 2));
    assert(!hm_path_snapshot_ok(CA_PATH_BLIT, 1u << 1));

    const struct ca_paths_viewport vp = {0, 0, 1242, 2688};
    const float matrix[16] = {
      2.0f / 1242, 0, 0, 0, 0, -2.0f / 2688, 0, 0,
      0, 0, 1, 0, -1, 1, 0, 1,
    };
    const float pad[4] = {0};
    float edge[5] = {10, 2368, 40, 2496, 1};
    const float shortcut_rect[6] = {928, 2368, 1056, 2496, 1, 1};
    uint8_t out[64 * 24];
    struct ca_paths_map map = {0};
    assert(ca_paths_begin(&map, 1242, 2688, 1));

    /* Old: infer coverage as if the application could not update buffer 1. */
    assert(ca_paths_cover(&map, CA_PATH_RECT, 0, &vp, matrix, pad,
                         (const uint8_t *)edge, sizeof edge, 1, 0));
    /* The actual GPU sees the later buffer contents inside the shortcut. */
    edge[0] = 940; edge[2] = 1000;
    assert(ca_paths_cut(&map, &vp, matrix, (const uint8_t *)shortcut_rect, 1, out, 64) == 0);
    ca_paths_end(&map);

    assert(ca_paths_begin(&map, 1242, 2688, 1));
    assert(ca_paths_cover(&map, CA_PATH_RECT, 0, &vp, matrix, pad,
                         (const uint8_t *)edge, sizeof edge, 1, 0));
    assert(ca_paths_cut(&map, &vp, matrix, (const uint8_t *)shortcut_rect, 1, out, 64) > 0);
    ca_paths_end(&map);

    /* New: GPU sees original draw data; only proven snapshots can shrink it. */
    assert(ca_paths_begin(&map, 1242, 2688, 1));
    full_if_unstable(&map, CA_PATH_RECT, (1u << 2) | padding);
    assert(ca_paths_cut(&map, &vp, matrix, (const uint8_t *)shortcut_rect, 1, out, 64) > 0);
    ca_paths_end(&map);
    puts("PASS: old map omits a live-buffer update; new guard conservatively preserves it");
}
"""
with tempfile.TemporaryDirectory() as temp:
    p = Path(temp)
    (p / "test.c").write_text(source)
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(plugin),
                    str(p / "test.c"), str(plugin / "ca_paths.c"), "-lm", "-o", str(p / "test")], check=True)
    subprocess.run([str(p / "test")], check=True)

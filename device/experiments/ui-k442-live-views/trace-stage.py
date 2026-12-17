#!/usr/bin/env python3
"""Stage bounded draw metadata witnesses while preserving K441's ABI."""
from pathlib import Path
import sys

out = Path(sys.argv[1]).resolve()
mesa = Path("build/mesa26-linux/mesa-26.3.1")
driver = mesa / "src/gallium/drivers/panfrost"
drm = mesa / "src/lapis-drm/lapis_drm.c"
base = Path("artifacts/.gpu-k441-txf.jJJhyL/mesa/src/gallium/drivers/panfrost")

source = drm.read_text()
anchor = "static _Thread_local unsigned content_waits;"
assert source.count(anchor) == 1
source = source.replace(anchor, anchor + '''

/* Report only contexts already selected by the adapter's bounded live
 * witness. No waits, flushes, memory maps or resource lifetime changes. */
bool lapis_k442_trace_key(uint64_t *commit, unsigned *op);
bool
lapis_k442_trace_key(uint64_t *commit, unsigned *op)
{
	static int live = -1;
	if (live < 0)
		live = !strcmp(getprogname(), "backboardd");
	if (!live || !content_commit)
		return false;
	*commit = content_commit;
	*op = content_op;
	return true;
}
''')
(out / drm.name).write_text(source)
source = (driver / "pan_cmdstream.c").read_text()
anchor = "static inline void\npanfrost_update_shader_state("
assert source.count(anchor) == 1
source = source.replace(anchor, (Path(__file__).with_name("trace-view.h").read_text() + "\n" + anchor))
anchor = '''   /* On Bifrost and older, the fragment shader descriptor is fused'''
assert source.count(anchor) == 1
source = source.replace(anchor, '''#if PAN_ARCH == 11
   if (frag)
      lapis_k442_trace_views(batch);
#endif

''' + anchor)
(out / "pan_cmdstream.c").write_text(source)
for n in ("pan_cmdstream.h", "pan_lapis_txf.h"):
    (out / n).write_bytes((base / n).read_bytes())

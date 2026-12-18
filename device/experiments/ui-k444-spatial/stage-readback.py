#!/usr/bin/env python3
"""Add explicitly intrusive live readbacks to a separate adapter build."""
from pathlib import Path
import sys

out=Path(sys.argv[1])
base=Path("artifacts/.gpu-k443-native-views.5xxIxE/lapis_hakios_metal.c")
s=base.read_text()
anchor="static int\nrun_draw(struct lapis_gpu *gpu, enum op_kind kind, struct draw *d, char *error, size_t error_size)"
assert s.count(anchor)==1
s=s.replace(anchor,Path(__file__).with_name("readback.h").read_text()+"\n"+anchor)
anchor="\tif (lapis_gpu_pass_begin3(gpu, targets, d->levels, d->clear, colors) != 0) {"
assert s.count(anchor)==1
s=s.replace(anchor,"\tconst unsigned k444_role = kind==OP_DRAW ? k444_before_draw(d) : 0;\n"+anchor)
anchor="\tif (r != 0) {\n\t\t/* liblapis_gallium's codes"
assert s.count(anchor)==1
s=s.replace(anchor,'''	if (!r && k444_role)
		k444_sample(k444_role==1?"blur-produced":"glass-XR",d->target,d->levels[0]);
'''+anchor)
(out/"lapis_hakios_metal.c").write_text(s)

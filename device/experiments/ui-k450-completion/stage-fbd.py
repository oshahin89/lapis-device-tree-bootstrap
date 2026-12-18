#!/usr/bin/env python3
from pathlib import Path
import sys
out=Path(sys.argv[1])
base=Path("artifacts/.gpu-k441-txf.jJJhyL/mesa/src/gallium/drivers/panfrost/pan_csf.c")
s=base.read_text()

def edit(a,b):
    global s
    assert s.count(a)==1,a
    s=s.replace(a,b)

anchor='void\nGENX(csf_emit_fbds)(struct panfrost_batch *batch, struct pan_fb_info *fb,'
edit(anchor,(Path(__file__).parent/"fbd-witness.h").read_text()+"\n"+anchor)
edit("      GENX(pan_emit_fbd)(fb, 0, tls, &batch->tiler_ctx, &fb_descs);",
"""      GENX(pan_emit_fbd)(fb, 0, tls, &batch->tiler_ctx, &fb_descs);
   k450_fbd_witness(batch,fb,&fb_descs);""")
edit("int\nGENX(csf_submit_batch)(struct panfrost_batch *batch)", "static bool k450_fbd_scope(uint64_t *,unsigned *);\nint\nGENX(csf_submit_batch)(struct panfrost_batch *batch)")
# Join actual submitted CS stream to kernel stream/sequence and userspace batch.
edit("   csf_prepare_gsubmit(ctx, &gsubmit, &qsubmit, 1);\n   ret = csf_submit_gsubmit(ctx, &gsubmit);\n   panthor_kmod_vm_sync_unlock",
"""   csf_prepare_gsubmit(ctx, &gsubmit, &qsubmit, 1);
   ret = csf_submit_gsubmit(ctx, &gsubmit);
   uint64_t k450_key=0;unsigned k450_op=0;
   if(k450_fbd_scope(&k450_key,&k450_op))
      fprintf(stderr,"K450 CS key=%llx op=%u batch=%llu stream=%llx size=%u sync=%llu result=%d\\n",
         (unsigned long long)k450_key,k450_op,(unsigned long long)batch->seqnum,
         (unsigned long long)cs_start,cs_size,(unsigned long long)vm_sync_signal_point,ret);
   panthor_kmod_vm_sync_unlock""")
(out/"pan_csf.c").write_text(s)

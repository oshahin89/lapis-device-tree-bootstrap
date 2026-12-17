# K419: present-path scoped cache maintenance did not change sampled XR

The operator observed a frozen, flickering Lock Screen after unlock/swipe.
Android was recovered, all 4 MiB plus header were captured, and boot_a was
restored and independently SHA-verified. The unwrapped payload retained
2,481,557 bytes, 26,658 lines, 429 flushes.

The presenter saw one reported plane, physical-line stride 64, row stride
9984, offset zero and 27,000,832 allocation bytes. K418's mandatory
zero-plane guard excluded this format. K419 recorded 14 stable pairs
(71.580–120.266 s); all pre/post fingerprints were equal, seed and sampled
group sequences unchanged, two distinct hashes over startup and steady
state per alternating surface. After the initial XR changes, SID 1 and
SID 3 repeated distinct tags. That is compatible with the observed
flicker; it is not proof of physical scanout timing or a persistent image
outside the sampled grid.

Live matched evidence (all times boot-relative):
- CB 108204985 presented candidate swap 170 (SID 1). The last traced
  batch (4, group 1 seq 170) had color 0 writeback and retired cleanly.
  CPU-visible render output at 108.209155 s and both reads of swap 170
  before conversion at 108.210436 s had tag a52251fe. This is the same
  SID/time association; swap 170's wait sequence was not captured.
- CB 119335814 wrote SID 1, with the final XR color target present as
  batch 57 attachment 0, writeback mask 07, group 1 seq 279. Render
  outcome valid at 119.403720 s; completion succeeded with actual fence.
  Swap 184 explicitly waited group 1 seq 279 successfully at
  119.403914 s. Its pre-conversion, before-cache and after-cache tags
  were all a52251fe. Swaps 192 and 209 waited seq 405 and 490 successfully
  and continued the stable output pattern. There is no producer record
  identifying their exact final render batches.
- The second live CB has 57 batches, including an intermediate target
  (batch 4, attachment 0, mip 1, seq 226) and final target (batch 57).
  No content from those private intermediate textures was recorded:
  the passive op cap and binding filters leave no live input records
  for either traced CB. Store mask and retirement do not establish
  proper shader input or output pixels.
- The standalone test again failed on reuse (one XR10 Store variation).
  Scoped maintenance and GPU copy both returned expected pixels. K418
  reproduced that isolated symptom in four Store cases. It is not
  equivalent to the presenter results.

The first demonstrated unchanged scene in this run is the CPU-visible
XR output of a completed composition before display conversion. The
display CPU read agrees; even extra scoped maintenance does not change
the sampled content. K414's full-surface stability is consistent with
this. Do not add presenter cache maintenance, change XR conversion,
or infer a specific upstream shader/texture fault. Before changing the
renderer, compare an independent GPU copy of final XR with the same CPU
tiles, and track a nonaliased source bound to a final display draw.

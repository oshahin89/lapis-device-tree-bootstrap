# K418: isolate the live XR10 presenter cache boundary

## Evidence and ownership path
- K416-reuse failed one defined BGRA8, split-buffer consumer check at
  first IOSurface reuse. The exact public CPU alias read became correct
  after scoped 64-byte `dc civac` and `dsb sy`; GPU-copy readback was
  correct. Both defined XR10 cases passed in that run. This distinguishes
  a CPU-visibility symptom in the small test; it does not prove the
  full-screen XR10 lock-screen freeze is the same fault.
- For direct textures, MiniIOSurface retains the object; its metadata
  occupies the first page. LapisGPU exports the following aligned pixel
  allocation as an IOSubMemoryDescriptor and binds it in the GPU VM
  page by page. Mesa/Panfrost imports the linear rows using the exported
  stride and offset. The observed XR surfaces use 1242x2688, stride
  9984, offset 0, 26,836,992 image bytes in a 27,000,832-byte import.
  The framebuffer reads the matching kernel pixel alias plus offset.
- Before submit, lapis-drm cleans/invalidate mapped CPU buffers and
  requests kernel sync for imported surfaces (with a seed-based skip).
  The Panfrost command stream completes its render and LapisGPU adds
  pre-/post-submit GPU cache maintenance and a memory sequence signal.
  The kernel wait checks the sequence and performs its existing GPU
  cache clean before returning; the userspace syncobj wait does not
  itself refresh the separately mapped public IOSurface.
- MiniIOMobileFramebuffer retains the swap surfaces and calls
  MiniIOSurfaceDrawn before conversion. BoardGPU asks LapisGPU to wait
  on active nonfatal groups, then calls flush_dcache64 for all bytes of
  the pixel allocation on the kernel alias. The actual built caches
  objects show per-page virtual-range coverage and 64-byte CIVAC with
  DMB and DSB, not an Apple-coherent no-op or a global CPU flush. Actual
  XR span and final sampled cache line are within the allocation.
- Open distinctions: the present wait is a snapshot of global queues,
  not per-surface ownership. It skips known fatal slots and treats only
  timeout as a drop; GPU clean timeout and slot-generation races are
  separate possibilities, not established in the K414 lock-screen run.
  K414's fixed per-surface full hashes are CPU observations, not proof
  that physical GPU contents were unchanged. K416-reuse also presents
  rotating XR frames that settle into a repeated visual pattern, despite
  its standalone XR10 check passing. The as-built framebuffer already
  performs the same cache operation type; do not blindly add a full
  flush, increase shader waits, or disable rendering.

## Targeted run replacing the two diagnostic flashes
K418 changes the framebuffer object only. The existing wait/cache
behavior remains unchanged. On the direct primary XR alias just before
conversion, take two 12x12 pre-reads, do the successful test's cache
operation on only those 144 sampled cache lines, then take two post-reads.
Check CTR_EL0 line size and exact bounds; record seed and submitted group
sequences around the sample to reject observed changes. An equal or
changing hash is sampled CPU evidence only; a group counter is not a
per-surface fence and cannot rule out every concurrent write. No GPU
jobs or new synchronization, no raw pixels, 125 records max. This is a
diagnostic, not the correction. Prefer this one run to prior K416 passive
and K417 perturbing pre-consumer traces; use those only if needed after
this result. The same K416-reuse standalone test remains in the ramdisk.
Capture promptly after the test log and a physical unlock/gesture check;
the existing 4 MiB ring can wrap with a much longer run.

Built with the K416-reuse compile/link inputs in a separate directory.
Verified reconstruction of the original K416-reuse payload, both ramdisks
byte-identical, identical boot arguments and Android tail, matching stock
boot layout and package SHA-256. No change to source work in progress,
CPU fallback, modem configuration, or backup. A real remedy still
requires observed failure at the matching presenter boundary or other
specific evidence, then visible responsive Home and passing regressions.

# k228: producer XR sample, same GPU configuration as k226

Local preparation only. Keep the known freeze-prone image off the handset
until separately authorized. See the boundary analysis in the k226 notes.

The only new runtime behavior is a bounded CPU-alias sample, on the
completion thread after a successful GPU fence, for the 1242 x 2688
direct XR output of backboardd. Reject ambiguous targets, fallback
textures, invalid mappings and unstable repeated reads. Use a read-only
IOSurface lock with AvoidSync. Use the original presenter's 12 x 12
sampling grid and hash its two 32-bit words per sample in the same order.
No changes to shader policy, GPU work, display/cache sync or iOS root
on the handset. No raw pixels logged. The collector enables at 82 s
monotonic uptime, emits at most one record per 400 ms, at most 190 total.

The parser pairs only an ordered, nearby presenter sample with a
unique matching successful completion record and rejects any observed
intervening target commit. This is not proof of backing lifetime or
a GPU-side readback; unseen writes/ID reuse, CPU cache visibility and
trace interleaving remain possible. A matching pair alone is not proof
of fresh pixels; compare varied content before the freeze with repeated
content after it. No usable pair is an inconclusive run, not a fix.

Host verification: compiler/link/signing completed, sparse hash stride
and word-order fixture passed, and synthetic pair matcher tests covered
matching, mismatch, wrong ordering, invalid read and an intervening
commit. Boot image roundtripped with original kernel, ADT, command line,
first ramdisk, Android tail, header metadata and vbmeta/trailer intact.
APFS audit found only the signed Metal plugin changed. Hardware not run.

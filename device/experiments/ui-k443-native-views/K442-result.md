# K442 raw hardware result

Capture verified independently as 4,198,400 bytes, SHA-256
`933c798c9856bd3d2fdb33f3bb9d98491d437840e2ed5bbbc125102600ac46d0`.
Valid SWEETLOG v1 and fixed records. Cumulative payload 3,288,370
bytes, 398 flushes, zero overwritten bytes.

Of thirteen isolated processes, ten exited zero and three exited
one. No timeout or spawn failure. The original fetch mask was 6,
the original mip chain mask f, filtered rebase 00 and filtered
chain 00. The five centered controls, native copy, Store and both
RT2 controls passed. The allocator record has 16 creates, 15
destroys, zero retired, 221 tail pages, 393 recycled pages and an
empty failure row.

## First isolated fetch failure

All three uploaded mip oracles passed. The first LOD 0 draw's
first lane read zero instead of 0x3120. LOD 1 and 2 subsequently
read 0x3220 and 0x3320. This is a failure of the result in the
first child, not evidence of a wrong nonzero integer selection.

K441 and K442 have byte-identical HakiosMetal adapters (SHA-256
`f4e6fb0260a1911b4d40441ecbc6b435f238b81d5b2c7a33a46f1ab8b81d7c98`).
The native compiler archive, original Lapis target object and
Valhall table-7 resource construction were preserved. K442
replaced only the DRM and command-stream trace objects. Its
Mach-O UUID changed from K441 7caa926bfb1e3c4f8c3917dd5c7e4e66 to
K442 13b8b342ba6e300eb6aa0217f64846b2, which selects a separate
native shader cache. K441 scheduled eight matrix processes
before the original fetch. K442 ran it as the first diagnostic
child. The trace function excludes that diagnostic process by
process name. The shader fixture, adapter, draw and readback
procedure were otherwise unchanged. Therefore cold variant
creation, process/order effects, first-draw Store/visibility and
transient resource state remain hypotheses. The capture does not
include the actual failed draw descriptor or a second attempt on
that exact pipeline and image. A single zero result cannot
establish which of them caused the failure. No table-7 correction
is reverted.

## View setup failure

The raw log shows both requested rebased views being refused and
all eight filtered-chain candidates receiving nil from
newTextureViewWithPixelFormat:textureType:levels:slices:. Neither
filtered child produces a K442 PIX oracle. The core explicitly
calls NOT_SERVED for new subclasses of the full-range texture.
Its adapter already validates ranges and owns the Metal view
wrapper; the missing native resource-view constructor is the
specific unsupported boundary. K442 did not test the 13-tap
shader's pixel correctness.

## Live BO 84 and BO 180

There are 73 raw bound-view records and 362 SBIconScrollView
lines. The live command at 79,596,826 us records BO 84 generation
1, texture slot 3, view mips 0–3 and layer 0, attached to the same
resource at mips 1, 2 and 3 in operations 76, 77 and 78. The
sampled resource is bound at op 80 and op 82 with a different
destination. The separate command at 105,101,709 us has an
analogous BO 180 generation 1 chain at operations 80–82 and a
consumer at op 84.

The attachment records establish the following actual
submission joins. The operation column is the flush trigger,
not necessarily the producer operation.

| Commit (us) | BO | Attached mip | Batch | Trigger op | Group 1 sequence |
|---:|---:|---:|---:|---:|---:|
| 79596826 | 84 | 0 | 5 | 76 | 17 |
| 79596826 | 84 | 1 | 6 | 77 | 18 |
| 79596826 | 84 | 2 | 7 | 78 | 19 |
| 79596826 | 84 | 3 | 8 | 80 | 20 |
| 105101709 | 180 | 0 | 3 | 80 | 97 |
| 105101709 | 180 | 1 | 4 | 81 | 98 |
| 105101709 | 180 | 2 | 5 | 82 | 99 |
| 105101709 | 180 | 3 | 6 | 83 | 100 |

All eight had successful completion witnesses. The traced
mip-batch records show attachment/writeback masks 03/03. The
draw-time clear/resolve masks use Gallium buffer bits (e.g. c)
rather than attachment-index bits. The sampled slot's full view
range overlaps each destination, while the shader uses a runtime
LOD. The capture gives no selected LOD value or intermediate
pixel oracle. Successful completed fences and attachment masks
do not establish correct pixel contents.

The first UIKit sendEvent record is at 124,017,982 us. Both
detailed commits precede it, including the 105-second window.
Therefore the shared-BO evidence is a real pre-gesture chain
but cannot independently establish the failing touch-driven
edge. The owner performed gestures and reported a frozen
physical display. K443 moves the later trace window to
125–155 seconds so the owner can interact before and during it.

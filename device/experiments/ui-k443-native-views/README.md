# K443 native texture views and first-use diagnostics

[K442 hardware analysis](K442-result.md) establishes the LOD0
first-child failure and the exact unsupported view boundary.
The K441 samplerless TEX_FETCH table-7 ABI remains intact.

## Scoped texture view implementation

Support same-format, uncompressed native offscreen 2D textures
and a single layer of a 2D array viewed as 2D, with a valid
nonempty mip range. Nested views use relative ranges and compose
the parent's backing base level and base layer. Each native
view owns a reference to the same Gallium resource and creates
its own sampler descriptor with explicit inclusive mip and
layer bounds. The Gallium texture descriptor generator computes
dimensions relative to the first level, emits payloads only for
the specified levels and layers, and supplies the relative
level range to Valhall. No full-range handle is returned for a
subrange request.

The Metal core retains the parent texture for ownership and
allocation accounting. The view has no extra pixel allocation.
Reads, writes, mip generation, texture copies and color attachment
levels translate from view-relative to backing-absolute mip
and layer. A view attachment requires a render-target-capable
backing resource. The current array allocations are sampler-only,
so an array-layer render target is still refused. The array
slice is sampled and read/written through its one-layer 2D view.
The existing resource-wide discard cannot accurately discard
a view subresource; for view DontCare stores the renderer may
retain contents. The original attachment behavior is preserved.
Format reinterpretation, swizzle, IOSurface or buffer-backed
views, cube/3D views, compressed formats and multiple viewed
array layers are outside the implemented scope and fail
explicitly. This is a scoped implementation with hardware
validation pending.

The pinned local [iDroid/metal2vulkan comparison](../../research/idroid/TECHNICAL_COMPARISON.md)
uses explicit subresource views and per-subresource tracking as
semantic references. K443 uses Gallium's own resource,
sampler-view, transfer and framebuffer interfaces. Vulkan
layout/ownership changes, shadow copies and scratch-copy
workarounds are not imported.

## First-use and full-range controls

The original fetch remains first in the startup test sequence.
Two new isolated children each use the same input/output allocation
through a five-draw sequence. Normal order is 0,0,1,2,0; reversed
order is 2,0,0,1,0. Each shader's pipeline is created lazily once
and reused for subsequent draws at the same level. Each completed
command has an independent exact pixel check. Expected masks are
1f. Compare the first step across processes and repeated use in
one process. Each child is fresh; the whole system and shared disk
cache are already active. This can discriminate an intermittent
first draw from a persistent LOD0 defect but cannot by itself
identify the native mechanism.

The independent full-range 13-tap FP16 test exercises the same
K442 shader and texture-3/inline-sampler-1 bindings without
texture views. Expected mask f covers LOD 0, 1, 2 and fractional
1.5. Failure at this stage is no longer confounded by view setup.
The new native view constructor then enables the previous rebased
and filtered mip-chain cases. Their expected masks are 3f and ff.
The rebased child additionally checks nested relative reads and
absolute parent writes, a view used as an attachment with partial
preservation, unrelated mips, format/range rejection and parent
lifetime. Test setup failures are recorded separately from pixel
mismatches. Original mip chain, five centered, native/Store and
both RT2 checks remain automatically scheduled. K441's matrix
modes remain callable.

## Live LOD evidence

The source-level word is sampled only for the known
variable_blur_downsample_frag_lph entry, in the existing bounded
BackBoard context, from its already-mapped CPU constant buffer
at Metal fragment slot 1 and the bound offset. The archived shader
interface identifies source_level at offset zero in that UBO,
and every explicit filtered texture operation uses it. The trace
records raw CPU bits, interpreted float, commit/op and the
known texture/sampler slots. No new GPU mapping, readback, wait,
or cache invalidation is performed. This is a CPU-side requested
value at draw time; GPU consumption and effective filtered LOD
still need hardware evidence. The later context is shifted from
105–145 to 125–155 seconds after the K442 capture established
that the first touch occurred at 124 seconds.

There are 16 isolated children; outcome slots 8–23 remain
persistent. Slots 0–7 retain K442 view summaries, 24 the
reversed fetch result, 25–26 the first CPU UBO witness of each
window, 27–28 allocator, 29 combined rebase and view contract,
30 filtered chain and 31 build marker. Full-range and normal
fetch sequence masks are in the raw ring. The first incorrect
live pixel remains unknown. An exact CPU LOD/view/attachment
join can justify a later separate instrumented readback at the
selected producer; the present live trace contains no readback.

## Validation

The relink reproduces the K442 raw Gallium before replacing only
lapis_target.o; the K441 lowering and K442 trace objects and
Valhall table-7 descriptor ABI are reused. K443 builds the
modified HakiOS core into its adapter. The mocked host test
compiles the actual staged view constructor and validates
nested intervals, a nonzero layer, actual shared resource
references, rejected bounds and allocation-failure cleanup.
The unchanged 13-tap native compiler fixtures and half oracle
passed. Hardware-rendered view and first-use tests remain
pending.

APFS inventory of all 96 entries shows precisely three modified
paths, the diagnostic executable, HakiosMetal adapter and Gallium
library. The verified boot layout reconstructs K442 exactly before
repacking. Kernel, Android tail, boot configuration and native
TEX_FETCH ABI remain unchanged. The full gzip and numbered ZIPs
reconstruct the same 64 MiB image. No phone manipulation occurred.

[Mobile instructions](mobile.md).

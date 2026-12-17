# K440 explicit-fetch and presentation experiments

Read the independently decoded [K439 result](K439-result.md) first.

## Fetch experiment

AIR `air.read_texture_2d.v4f32` supplies unsigned integer coordinates and
LOD. `air_intrinsics.c` lowers it to NIR `txf` with a discrete LOD
source and no Metal sampler operand. Panfrost
`pan_nir_lower_res_indices.c:va_lower_tex` deliberately gives samplerless
ops sampler table 3, index 0. That is the backend's existing descriptor
ABI. `pan_nir_lower_tex.c` packs texture table 4 and the texture index
with that sampler handle. The checked Valhall binary uses `TEX_FETCH`.
For the constant slot-0 fixtures its handle is `0x20001800`;
the adjacent explicit-LOD word is `0x00000000`, `0x01000000` or
`0x02000000`. The K439 matrix slot-1 fixture uses the separate wide
texture handle for texture table 4, index 1 with sampler table 3,
index 0. The tested texture views start at mip 0 and end at mip 2.
K439 does not record a per-draw raw sampler or texture descriptor
dump or expose hardware effective LOD.

Lapis Gallium's `bind_stage` gives inline definitions precedence over
an explicit sampler, then uses its default. The stage can also reach
Panfrost's fallback when no sampler array is bound. Gallium packs
NONE/NEAREST into the Mali mipmap-mode field. The K439 matrix explicitly
declares and binds slot 0, which controls the descriptor consumed
by the hardware fetch. A change to AIR sampler_index alone would be
overridden in the Valhall resource-lowering path. Changing the live
slot-0 descriptor would also affect filtered operations sharing it.
A production change needs a dedicated internal descriptor indexed by
samplerless mip-capable TXF alone, with descriptor emission, resource
count, program cache versioning and mixed TXF/filter tests verified
together. Buffer/MS fetch, normal Metal samplers, inline samplers and
LOD-zero/non-mipmapped targets require checks. This experiment leaves
that ABI and the persistent shader caches intact.

The first eight K439 matrix children run unchanged. Next run the two
unmodified failure controls and matched test-only NEAREST children.
For the assisted shaders the sole AIR interface change is an unused
sampler declaration at index 0. The selected Metal draw binds nearest
image/mip filtering at clamp 0/2 only for that diagnostic. All six
baseline/assisted AIR fixtures compile to identical native
instructions at each corresponding LOD. The mip chains cover distinct
and shared textures, each with separate submission/readbacks and with
one batched submission. Three already-passing corners, two centered
anchors, native and Store controls follow. Previously passing corner
cases 07 and 08 remain callable; omitting them from automatic launch
keeps the 19-child budget and makes higher-value tests run early.
GPU init failure produces explicit skipped records as in K439.

Slots 0–7 retain the matrix, 8–26 outcomes, 27–28 allocator evidence.
Slot 29 contains baseline chain pass mask, 30 assisted fetch mask
(bits LOD 0–2), and 31 assisted chain pass mask (distinct split,
distinct batch, alias split, alias batch in ascending bit order).
The original fetch has a normal terminal row and a raw-ring pass mask.
A recovered assisted fetch yields mask 7. A recovered assisted chain
yields mask f. Separate alias or batched failures after a recovered
direct fetch prioritize ordering, writeback and view identity.
Failure of assisted direct fetch after matrix passes points to the
changed fixture context, LOD 2 or the actual binding. Split-chain
readbacks add synchronization, so interpret them separately. These
are predicted hardware results.

## Separate presentation image

At about 60 seconds after launch, the alternate image runs an
independent BGRA8 control through the existing native IOMobileFramebuffer
queue. It first prepares and verifies four small shared IOSurfaces.
Two are CPU-written and two are produced by GPU draw, Store and
texture-to-IOSurface blit. Each pair uses the same calibrated pixels
with a colored block in the upper-left and lower-right corners. Each
phase submits that distinct surface on layer 0 for approximately three
seconds. No brightness field or panel register is written. The
compositor continues running, so it can interleave normal swaps.

The retained rows 0–3 report the verified source, IOSurface ID and
submitted swap-ID interval. The capture auditor requires that ID and
the interval to compare expected pixels to the existing converted
and CPU-mapped framebuffer samples. The source oracle validates
every pixel before submitting, while the kernel framebuffer witness
samples a 12-by-12 grid. A swap return only confirms the call was
accepted. If no pattern-correlated samples or visible changes appear,
check for queue interleaving or early setup failure first. A physically
visible matching sequence demonstrates the native path can present
these known BGRA frames. If tagged samples match in the mapping and
the physical screen still shows the old scene, the remaining boundary
includes scanout timing/identity after the CPU mapping. Actual
physical observation remains necessary. This test bypasses QuartzCore
composition and XR conversion. It can briefly overwrite the scene
while collecting the control and adds limited CPU/GPU work.

Next trace the first reproducible post-touch QuartzCore transaction.
Record sampled view generation and exact mip/layer at bound descriptor
creation, attachment load/store and per-pass producer/writeback mask,
using actual submit ranges and fence keys. Keep that bounded trace
separate from a calibrated intermediate readback. Compare same
allocation/different mip against equivalent distinct allocations,
then sample the first unexpected XR producer. Current capture
retention leaves this as the next live investigation.

## Offline validation and scope

Both APFS inventories verified all 96 entries against K439 with only
`/bin/lapis_content_test` changing. Both builds rebuilt an identical
HakiosMetal adapter, reused the exact K439 kernel, boot args, ADT and
Android tail, and round-tripped the boot payload against the stock
layout. `test-native.sh` checks AIR interfaces and the three pairs of
native instruction streams. The retention fixture passed over more
than one ring of console traffic. Each gzip decompresses byte-for-byte
and each four-part ZIP set reconstructs its gzip byte-for-byte.
Production renderer, modem, CPU fallback, storage offsets and Android
components are outside these changes. Mobile download, iOS boot and
physical display checks for these images remain pending.

[Mobile testing commands](mobile.md)

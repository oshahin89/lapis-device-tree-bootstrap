# K444 spatial oracle and isolated filtered-chain diagnostics

[K443 hardware evidence](K443-result.md) verifies the native
views and integer controls. The old filtered comparison used
an invalid uniform expectation at zero-border samples.

## Spatial controls

The independent `spatial-oracle.py` constructs reference grids
from coordinates, image/mip dimensions, bilinear border
weights, fractional LOD and explicit half rounding. It exactly
predicts every reported old full-range and rebased corner and
mismatch count and the first chain's partial mismatch count.
It generates the reference arrays used by the new fixture,
independent of the observed hardware pixel values.

The clamp-to-zero and clamp-to-edge modes run in separate
children. The edge shaders are the existing authored shader
with only the inline sampler address fields changed to edge.
Four uniform full-range LOD instances compare every lane,
with independent interior and boundary mismatch counts.
A fifth draw uses a nonuniform block pattern, with independently
computed edge/zero boundary expectations. A sixth draw
uses the interior-only scissor, validates its written pixels
and the untouched destination sentinel. Expected mask 3f for
each full-range control. The rebased view tests reuse the
appropriate spatial grids for absolute levels 1, 2 and
fractional 1.5, including both array-layer cases. Its original
contract stays intact. Expected rebase 3f and contract 1.

Each of the eight original filtered-chain permutations has
its own isolated child. The producer compares every half word
with the computed spatial grid. The consumer compares against
a CPU filter of that nonuniform producer grid. For Load,
outside the scissor must retain 3800; for DontCare only the
written region has a defined expectation. An independent
source-preservation check remains. Expected combined mask ff.
Fixed slot 30 records attempted and passing permutation bits.
The signal handler prints checkpoint, fault address, PC and
LR using async-safe operations. The child logs loaded image
bases to resolve those addresses later. Phase marks encompass
construction, uploads, views, producer/consumer encodes,
completion, readbacks and autorelease-pool drain.

The 18-child boot schedule prioritizes the spatial controls and
eight permutations, then the unassisted integer fixtures, the
fractional centered anchor, native copy, Store and both RT2
controls. Other K441 centered/matrix and K443 repeated fetch
modes remain callable; the fixed schedule is limited to avoid
reintroducing the known group-pool tail exhaustion. Outcome
slots 8–24 plus 31 retain each exit/signal/timeout. Slots 25–26
are preserved for live LOD, 27–28 allocator, 29 view result,
30 chain summary. The final outcome occupies slot 31, so the
build marker also appears in the raw log.

## Two independently identifiable images

Primary `k444-spatial-a.img` uses exactly the existing K443
renderer binaries and live trace. Its only changed APFS path
is the diagnostic executable. This preserves the validated
dedicated TEX_FETCH sampler and native view implementation.
It changes tests, with no production renderer modification.

Optional `k444-readback-a.img` runs the identical diagnostic
sequence and changes the core adapter only to make a
deliberately intrusive, bounded live observation. In one
later selected command, for a same full-range RGBA16Float
resource, it selects the adjacent-mip producer chain when
the already-mapped CPU source-level float equals destination
mip minus one. It samples the requested source before and
produced RT0 after each of up to five blur draws. It records
up to the first 32 bytes of the known CPU constant block
and uses the existing command/op trace. If a subsequent
glass-background draw uses that same source and XR RT0, it
samples base/last source and XR output. It emits per-region
fingerprints and half-word payloads. Levels at or below
2048 pixels have full readback; larger levels use two 4x4
probes (corner/center). Readback skips unspecified RT0 Store
DontCare contents. The auditor validates complete word
streams and correlates matching producer/consumer rectangles.
The snapshots do not by themselves supply a full live shader
oracle, which needs actual varying coordinates, effective
GPU LOD, all constants and the proper source footprint.

The readback function invokes the existing Gallium transfer
read path, which can flush batches and wait for writers.
It can alter submission boundaries, timing and resource
visibility. Compare the same physical gesture window
against the primary image before interpreting any change.
No readbacks or added synchronization affect the primary
renderer. If no matching adjacent-mip chain/consumer is
selected, report that scope and do not infer its pixels.
No production fix is proposed from these observations.
Pinned [iDroid research](../../research/idroid/TECHNICAL_COMPARISON.md)
continues to inform exact subresource identity and producer
ordering, without importing Vulkan-specific mechanisms.

## Offline validation

Both unchanged synthetic shader pairs compile to 13 half
filtered native instructions with the same binding handle;
the edge variants differ only in the sampler address word.
Independent full-range and chain predictions were cross-checked
against the reported old pixel summaries. Mocked native view
contract, retained-record parser, R32 oracle and readback
integrity checks passed. The primary adapter and Gallium
library compare byte-for-byte against K443. The readback
adapter relinks with the exact same Gallium library. Each
image reconstructs the K443 boot layout prior to repack and
checks 96 APFS entries. Changed paths are test executable
only (primary), test executable and adapter (readback).
Kernel, Android tail and boot configuration are preserved.
Hardware oracle and crash localization remain pending.

Test the primary image first, restore/verify stock, then
test the optional readback image using comparable gestures.
[Mobile preparation and recovery instructions](mobile.md).

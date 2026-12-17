# K441 production Valhall integer texture fetch

[K440 hardware evidence](K440-result.md) establishes both the original
failures and the test-only sampler reference. K440 remains a known
comparison image.

## Descriptor ABI

On G615/architecture 11, samplerless NIR `txf` for mip-capable 1D,
2D, 3D or cube targets now addresses private resource table 7, index 0.
The draw owns a single aligned backend sampler in this table with
nearest mip/image selection, zero bias, a 0–31 clamp and ordinary
clamp-to-edge defaults. The texture view still supplies its base,
last level, extent, format and layers. Rect, buffer and multisample
fetch retain their previous path. Normal samples, inline and explicit
samplers continue to use the unchanged application sampler table 3.
The fixed handle does not consume a Metal sampler slot.

On architecture 11 the previously unused padded eighth table entry
now points to one 32-byte packed descriptor directly after the
128-byte table array. Compile-time assertions verify table numbering
and alignment. The table count remains eight and the resource-size
field is one descriptor. The allocation is per emitted resource table,
so there is no mutable global sampler state or stale dependency on
whether a stage has bound application sampler 0. Other architectures
retain the old allocation size and sampler index.

The original AIR instructions and explicit LOD operands are unchanged.
Production Gallium lowering changes the fixed Valhall handle, e.g.
texture table 4 index 0 from `0x20001800` to `0x20003800` for sampler
table 3 versus 7. For runtime LOD on texture slot 1 it changes
`0x20011800` to `0x20013800`. Native checks verify that the paired
constant LOD 0–2 and runtime slot 1 fixtures emit TEX_FETCH and
retain their LOD encoding. A combined shader emits TEX_FETCH with
the new table and keeps its inline filtered operation on table 3.
The centered filtered and fractional-LOD and MRT tile-load fixtures are
byte-identical under both lowerings. Host tests also cover independent
explicit sampler index 5, excluded dimensions and architecture 12.

The backend lowering runs inside each native program variant's compile
path, after the reusable specialized NIR cache. The Mach-O dynamic
library has a different `LC_UUID` and the Darwin Panfrost machine-code
cache uses that as its key, so variants compiled with the old descriptor
ABI cannot be reused by K441. The pre-lowering AIR specialization cache
keeps its version and remains usable. No previous cache files are
removed.

## K441 hardware regression schedule

The original eight matrix children now expect all lanes to match despite
the test binding's mip mode. Slots 8–26 retain 19 terminal outcomes.
The original unassisted fetch and chain controls run automatically
without the NEAREST test binding. Their expected masks are 7 and f
respectively. Slots 29 and 30 retain those masks. All five centered
controls (including fractional), native copy, Store and RT2 BGRA/XR
framebuffer-fetch/MRT run after. K440's assist modes and other corner
controls remain callable, outside the boot budget. Slot 31 marks K441.
GPU allocator results remain in 27–28.

Archive validation reconstructed the exact original raw Gallium,
recompiled only the lowering and Valhall 11 command-stream objects,
verified the distinct cache UUID, and compared the rebuilt HakiosMetal
adapter byte-for-byte. APFS inventory differs from K440 at precisely
`/lib/liblapis_gallium.dylib` and `/bin/lapis_content_test`. The
kernel, ADT, boot arguments and Android tail are unchanged. Native
compiler checks, the fixed-record ring-overflow test,
Termux extraction shell blocks and boot gzip/ZIP byte round trips
are offline checks. Hardware fetch, chain, visual and all additional
K441 regression outcomes remain pending.

The primary image preserves the same bounded trace-only compositor
instrumentation as K440. Capture after lock, swipe and Home activity
before the ring wraps where practical. If needed, a subsequent
diagnostic should bind the observation to one specific producer/consumer
edge and separate metadata-only tracing from any readback. The raw
K440 traces do not establish exact sampled mip/layer or the first
incorrect variable-blur or glass operation.

[Termux and recovery commands](mobile.md)

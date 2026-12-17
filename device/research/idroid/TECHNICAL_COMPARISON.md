# iDroid as an independent reference for native Lapis

## Revisions and what is inspectable

An independent checkout (outside Lapis) was inspected at
[iDroid main 2ab86195aef763ba3857a4fb9de28423821d7c7b](https://github.com/tiann/iDroid/tree/2ab86195aef763ba3857a4fb9de28423821d7c7b).
Relevant release tags: [v0.5](https://github.com/tiann/iDroid/releases/tag/v0.5)
45d4d3555579f8559c50af30fed0b27c101c5cef; [v0.8](https://github.com/tiann/iDroid/releases/tag/v0.8)
5513f0fb126205b2e983ee9810548dd8be78907d; [v0.9](https://github.com/tiann/iDroid/releases/tag/v0.9)
aece28c4397b62867bc1e15aee2493803c16ffad; [v0.10](https://github.com/tiann/iDroid/releases/tag/v0.10)
e8f8d3c0f891f1e9f5610ba3733294df0a3aa63c.
There are no gitlinks/submodules at the checked tree. The
[GPU lockfile](https://github.com/tiann/iDroid/blob/2ab86195aef763ba3857a4fb9de28423821d7c7b/gpu/sources.lock)
and patch series define the combined source, not the unpatched dependency alone.

| Component | Pinned source and availability |
|---|---|
| Kernel compatibility and Android host | iDroid tree: kernel, guest glue, Android panel, host and GPU patches are public. |
| reims-vgpu | [35ae0d81e4ed4563c852cbee201f7913cca32817](https://github.com/steelbrain/reims-vgpu/commit/35ae0d81e4ed4563c852cbee201f7913cca32817), separate public source checked out; guest Metal bundle and host device. |
| AIR and Vulkan runtime | [metal2vulkan 13d88d6e636b3b8052906604d8ec29a11eb212ec](https://github.com/steelbrain/metal2vulkan/commit/13d88d6e636b3b8052906604d8ec29a11eb212ec), public source checked out. |
| Alternate Android driver | libadrenotools 8fae8ce254dfc1344527e05301e43f37dea2df80 and Mesa fe24cbaefe403aad62f8f4705612a68cbf68cc9a per lock; Mesa + Turnip patches are not the proprietary system ARM driver. |
| Apple and vendor code | QuartzCore, BackBoard, SpringBoard and iOS system frameworks are not iDroid open source. Treat their shader bodies, private framework scheduling and proprietary Android driver internals as **unverifiable because source code is unavailable**. Public tests, traces, bundled glue and checked-in metadata do not erase that boundary. |

License checkpoint: [iDroid LICENSE](https://github.com/tiann/iDroid/blob/2ab86195aef763ba3857a4fb9de28423821d7c7b/LICENSE) is GPLv3; some iDroid files explicitly say GPL-3.0-or-later. The pinned reims-vgpu and metal2vulkan LICENSEs/Cargo metadata offer GPL-2.0-or-later OR LGPL-3.0-or-later. Check per-file notices and patch provenance before any reuse, plus linked dependencies and Mesa notices. There is **no imported upstream code, fixture, metallib or Apple binary** in this change. The reference model here is independently written.

## Architecture: same Metal inputs, different implementations

See the pinned [upstream GPU manual](https://github.com/tiann/iDroid/blob/2ab86195aef763ba3857a4fb9de28423821d7c7b/gpu/README.md) and [architecture overview](https://github.com/tiann/iDroid/blob/2ab86195aef763ba3857a4fb9de28423821d7c7b/README.md).
iOS arm64 processes run on the Android CPU, intercepted by seccomp and serviced
by ikernel (Mach/BSD/I/O Kit compatibility); this is not native XNU or CPU
emulation. The reims guest Metal bundle reaches RgfxAccelerator; the
`kernel/gpu.cpp` / `gpu_link.h` socket connects to the Android GPU host.
The host owns shared regions, contexts and events. metal2vulkan's AIR reader
and translator emit SPIR-V; the runtime's texture, pipeline, render pass,
encoder and queue code maps Metal operations to Vulkan. The guest IOSurface
implementation is `kernel/iosurface.cpp`; Android presentation follows
`kernel/display_link.h`, `gpu/host/gpu-host.cpp`, `display_gate.hpp` and
`display_out.hpp`, with the swap drawn into an AHardwareBuffer and relayed
to the app's Android layer. It supports Android-driver feature negotiation,
alternate Turnip on appropriate Adreno, and explicit reduced modes in which
BackBoard can still composite on CPU. Results reported in reduced mode are
not evidence of GPU-accelerated BackBoard.

Lapis is native XNU: HakiosMetal/AIR-to-NIR → Gallium Panfrost/Valhall →
lapis-drm/native CSF → MiniIOSurface → MiniIOMobileFramebuffer/XR
presentation. Staged K433 adapter and K432 Gallium sources are the verified
production baseline for the controls. `lapis_target.c` binds Gallium
views and state; `LapisGPU.cpp:surfaceBuffer` retains and aliases IOSurface
memory through an IOMemoryDescriptor; `lapis_gpu.c:lapis_gpu_surface_drawn`
waits native groups; the existing `apply.py:lapisXRLayer` path converts
XR backing to BGRA. A Vulkan layout transition, coherent host mapping,
VkFence or AHardwareBuffer modifier is not the corresponding native
object or ownership transition; compare outcomes and exact subresources.

## Findings and controlled decisions

| Classification | Upstream evidence | Lapis counterpart, test and limits |
|---|---|---|
| **Verified and directly applicable** as a test contract; high confidence | [metal2vulkan emit.rs:read_texel](https://github.com/steelbrain/metal2vulkan/blob/13d88d6e636b3b8052906604d8ec29a11eb212ec/crates/metal2vulkan/src/lower/texture/emit.rs#L1684) passes the integer level to image fetch for plain sampled-image reads with no sampler. Storage reads select an explicit level view; reads with sampler addressing are separate. [vk_sampler](https://github.com/steelbrain/metal2vulkan/blob/13d88d6e636b3b8052906604d8ec29a11eb212ec/crates/metal2vulkan/src/metal/sampler.rs#L322) and [runtime LOD clamps](https://github.com/steelbrain/metal2vulkan/blob/13d88d6e636b3b8052906604d8ec29a11eb212ec/crates/metal2vulkan-runtime/src/sampler.rs#L106) separately handle normalized sample min/max and mip filtering. | K435 proves only that changing the fallback binding to an explicit sampler changes native integer output from mip 0 to requested mip. Staged `default_sampler` (2721) implicitly zeros LOD clamps and selects NONE; `bind_stage` fills holes and prioritizes inline then explicit then fallback. After K437, cross NONE/NEAREST with [0,0]/[0,2] independently on unchanged shader/resource, slots 0/1; baseline marker 3000 vs desired 3400/3800 at 1/2. Separate plain fetch from filtered txl, don't change the global default. Vulkan lowering is a semantic comparator, not hardware proof. |
| **Promising but requires validation**; high confidence implementation gap, low confidence live causality | [runtime texture.rs:new_texture_view](https://github.com/steelbrain/metal2vulkan/blob/13d88d6e636b3b8052906604d8ec29a11eb212ec/crates/metal2vulkan-runtime/src/texture.rs#L6884) uses explicit Vulkan subresource identity/ranges. [#2836](https://github.com/tiann/iDroid/pull/2836), [f3c5dd0c3fb0eed37f34fb63c235c0f555302ab0](https://github.com/tiann/iDroid/commit/f3c5dd0c3fb0eed37f34fb63c235c0f555302ab0), `Runtime-reuse-clean-shadow-subresources-*`, tracks mip/layer dirty validity across passes; `seeded_shadow_skips_clean_mipmap_levels_across_passes` regression. | Lapis Gallium `tex_view` uses/caches a default full-range view; `hakios_metal_texture_new_view` in staged K433 is NOT_SERVED for nontrivial native texture views. CA aliases full unchanged ranges in `hakiosViewWithPixelFormat:`. K436 did not log a view refusal. A base-rebased test should return marker 3400 as view level 0 of base mip 1; first trace actual views, ranges, resource identities and writes. Object reuse alone is not proof of mip overlap; no shadow-copy port until a wrong edge is demonstrated. |
| **Promising but requires validation**; high-match live pass family | [#2559](https://github.com/tiann/iDroid/pull/2559), [b8ea48182cfe902732d334400d9440bcad430fc5](https://github.com/tiann/iDroid/commit/b8ea48182cfe902732d334400d9440bcad430fc5), `Gpu.java`/boot script switches use of render-pass handling for Core Animation variable blur. [In-place notes](https://github.com/tiann/iDroid/blob/2ab86195aef763ba3857a4fb9de28423821d7c7b/docs/gpu/in-place-attachment-reads.md), [#2590](https://github.com/tiann/iDroid/pull/2590), [ae067158c0efb578911fc27c714eb1d73fb43a88](https://github.com/tiann/iDroid/commit/ae067158c0efb578911fc27c714eb1d73fb43a88), order reads after unflagged writes. | K436 shows RGBA16Float downsample → variable-blur downsample → glass→XR, but no correct reference samples yet. Witness the first wrong source/attachment edge: operation index, resource ID/view generation, mip/layer, render rectangle, load/store, producer and consumer sequence, then scoped nonzero readback. If independently verified pixels diverge first at subresource reuse, vary same-resource/distinct and split/shared before changing pass structure. A Vulkan render pass is not a Gallium or native CSF pass; never turn the upstream switch into a blind Lapis patch. |
| **Promising but requires validation**; high-confidence useful reference fixture | Pinned `tests/guest/metalfetch.m` and GPU manual: `THREE` uses stored color plus RGBA16Float and R32Float scratch; `MIXED`, `NOSEED`, `READ0`, `SMALL`, `BLEND`, `SURFACE` and `HEAP` probe untouched coverage, scissored load, aliasing, mixed writes and in-place reads. [#2635](https://github.com/tiann/iDroid/pull/2635), [8fb290a18602a6393d2e592eb920d79887b514c5](https://github.com/tiann/iDroid/commit/8fb290a18602a6393d2e592eb920d79887b514c5) covers fetching draws where Vulkan lacks rasterization order. | Lapis RT2 hole/dense checks pass, but lone-RT2 raw remains a failing informational probe. Extend independent Lapis fixture only after seeing live RT2 topology: color-0-only write followed by RT2 fetch, disjoint scissor, Load+Store and aliased vs distinct scratch. Expected covered/noncovered values must differ. None of this establishes the intermittent BGRA8 Store cause or makes Vulkan barriers interchangeable with Panfrost. |
| **Backend-specific and not directly applicable**; verified issue mechanism | [#152](https://github.com/tiann/iDroid/pull/152), [f4a5c29d6824f0c4bc4ad1768665762c42ee68be](https://github.com/tiann/iDroid/commit/f4a5c29d6824f0c4bc4ad1768665762c42ee68be), lowers otherwise refused XR/TwoPlaneBlend pipelines used by WebKit ([#113](https://github.com/tiann/iDroid/issues/113), [#294](https://github.com/tiann/iDroid/issues/294)). [#2887](https://github.com/tiann/iDroid/pull/2887), [e8f8d3c0f891f1e9f5610ba3733294df0a3aa63c](https://github.com/tiann/iDroid/commit/e8f8d3c0f891f1e9f5610ba3733294df0a3aa63c), `bgr10_needs_dual_src`, adds shader blending for Vulkan without dualSrcBlend. | Lapis format 115 and BGR10_XR 554/555 use RGBA16F; BGRA10_XR 552/553 uses raw RGBA16_UNORM in the verified path. Do not equate these representations, extended values or alpha-plane semantics. A useful test is nonzero color+alpha with matched render blend factors and readback pre/post conversion *if* a live XR pass is first wrong. K436's format-115 crash is not a documented dual-source refusal. |
| **Backend-specific and not directly applicable**; verified scope | [#2258](https://github.com/tiann/iDroid/pull/2258), [142a2f2c232a7eb1513f8f9bd59237e2b7946901](https://github.com/tiann/iDroid/commit/142a2f2c232a7eb1513f8f9bd59237e2b7946901), specifically gates AFBC 2D optimal color and declared Shared-heap maintenance on ARM proprietary driverVersion 0x0c401000 (tested on Immortalis-G925). [#2483](https://github.com/tiann/iDroid/pull/2483), [a0ccdf0f4ab30422ed59f0c8723cf93fed50dfda](https://github.com/tiann/iDroid/commit/a0ccdf0f4ab30422ed59f0c8723cf93fed50dfda), requests non-coherent host imports on PanVK where the GPU does not snoop. | Neither applies to the native driver/version identity. Only test native layout/heap/cache visibility when exact surface modifier, ownership and documented coherence contradict an independent GPU/CPU comparison. K436 paired CPU witnesses remained equal; global AFBC disable/cache flush is unjustified. |
| **Backend-specific and not directly applicable**; different control | [#1500](https://github.com/tiann/iDroid/issues/1500), [#1587](https://github.com/tiann/iDroid/pull/1587), [e64c15fbcca02b82623cb7899f80e7e503c93e97](https://github.com/tiann/iDroid/commit/e64c15fbcca02b82623cb7899f80e7e503c93e97), `sample_offset` fixes runtime signed offsets for **pixel-coordinate nearest** samplers. [#2772](https://github.com/tiann/iDroid/pull/2772) takes constexpr sampler constants directly from AIR call sites when applicable. | K435 filtered fixtures are **normalized, image-linear, zero-border**, with zero coordinate offsets. K436 never reached that matrix. Separate sample semantics; check live AIR metadata only if trace finds an affected call-site form. |
| **Unverifiable because source code is unavailable** as a common-root-cause claim | [#1601](https://github.com/tiann/iDroid/issues/1601) includes a report on Redmi Note 15 Pro 5G / G615 MC2; another MT6878 G615 MC2 report records Vulkan device loss before a display stall. The issue also covers a distinct MC6 device. [#472](https://github.com/tiann/iDroid/issues/472) reports pipeline refusal for missing Vulkan dual-source blend. | Native logs identify MT6878, Mali-G615 MC2 / Valhall CSF, GPU_ID b8a31030 and MMU_FEATURES 2830. iDroid lists tested G715/G925 and G615 MC6 configurations; variant, driver and fallback mode are material. K436 has successful native fences and no correlated BackBoard exit or device loss. Compare observable causal sequence, not label or phone name. |
| **Unrelated** without a matching signature | Pinned [known issues](https://github.com/tiann/iDroid/blob/2ab86195aef763ba3857a4fb9de28423821d7c7b/KNOWN-ISSUES.md) documents early icons crash (#6), firmware bootstrap daemon (#43), host gesture interception (#87) and Adreno 740 driver negotiation [#367](https://github.com/tiann/iDroid/issues/367)/[#396](https://github.com/tiann/iDroid/pull/396). | Lapis logs Home hit-testing despite stale/dark XR. Do not replace native gesture stack, boot architecture, icon cache or Mali driver on those symptom reports. |
| **Promising but requires validation** diagnostically; no verified common SIGSEGV | iDroid source has pipeline/compile boundary isolation and refusal paths (public runtime `pipeline.rs`, host pipeline tracing [#2747](https://github.com/tiann/iDroid/pull/2747)). Its translator documentation cautions against reusing cached outputs across incompatible versions. | K436 logged a link call but no user PC or completed bind/submit for the failed case. K437 isolates processes and captures checkpoints; keep pipeline caches unchanged across this run. K435 passing and an older K427 signal do not establish the same bug. A versioning/cache invalidation experiment should require concrete mismatched cache evidence, not precede this reproduction. |

## Offline oracle and priority

Run `python3 -B device/research/idroid/lod-oracle.py`. The original clean-room
oracle uses exact rational bilinear weights, fractional-mip interpolation,
and half encoding. It checks all 256 positions per filtered configuration,
plus plain integer and rebased-view marker semantics. It does not execute
Metal, iDroid, Vulkan, AIR or a GPU. The original corner/center/last values
for LOD 0 are 2800/3000/3000, LOD 1 are 2c00/3400/3400, LOD 2 are
3000/3800/3800, and LOD 1.5 are 2e00/3600/3600. Centered results are
uniform 3000, 3400, 3800 and 3600. A separate public Vulkan runner would
need a shader toolchain and must use OpImageFetch versus explicit sampled
LOD as separate fixtures. No Vulkan runtime result is asserted here.

The next order is: (1) K437 isolated controls, no production changes;
(2) if centered results validate, a bounded witness on the actual downsample
producer/consumer and subresource identities through glass/coverage to XR;
(3) a narrowly justified test based on the first mismatch, independently
of the BGRA8 shared Store issue. iDroid has not established a direct
production renderer fix for Lapis.

### Adjacent source and tests worth keeping

- [Safari tile alignment change #587](https://github.com/tiann/iDroid/pull/587),
  [bea7ecfb2aa0a63f3e20ccd43b1b3a0c880bf98c](https://github.com/tiann/iDroid/commit/bea7ecfb2aa0a63f3e20ccd43b1b3a0c880bf98c)
  and `docs/gpu/surface-cache-alignment.md`: a stride accepted by a copy
  was not eligible for direct linear reuse. `RgfxIOSurface.mm:placeInPlace`
  could therefore generate separate copies; the investigation also checked
  commit ordering across queues. **Promising diagnostic, not a transferred
  fix:** fingerprint actual backing, plane, pitch, generation and queue order
  as well as surface ID; require a causal tag difference before changing
  Lapis import or scanout. Host `frame_trace.hpp:FrameTrace` additionally
  separates present request ID, monotonic phases and releasing older buffers.
- Pinned public metal2vulkan fixtures include
  `crates/metal2vulkan-validation/fixtures/public/engine/mip_level_sampling.metal`
  (implicit/bias, not the K436 constant/dynamic explicit suite),
  `crates/metal2vulkan-conformance/src/cases/sampler_bind_clamps.rs`,
  `sampler-mip-{not-mipmapped,nearest,linear}.json` recordings, and
  `crates/metal2vulkan-runtime/src/tests/mipmaps.rs`. Use as references
  to distinguish sampler-clamp vs texture-view range and shader sampling
  vs blit-generated mips. None is an observed iDroid run of the exact K436 fixture.
- The patch `Android-a-driver-s-pipeline-compile-that-faults-fail.patch`
  fences the native Android vendor create call via `created_through_cache`
  and a driver guard. **Backend-specific**: neither that guarded call nor
  the corresponding crashing PC has been observed on XNU. The iDroid
  idle/growth-based Vulkan pipeline cache persistence is likewise not a
  stale-shader correction. Do not import its guard or reopen the completed
  cache investigation without fresh, specific evidence.
- In the PanVK route, present uses a linear AHardwareBuffer and a polled
  acquire fence where Android display import demands it; internal AFBC can
  remain enabled. **Backend-specific**: Lapis does not present through
  Android SurfaceFlinger, so compare the native producer/present sequence,
  not the fallback switch or synchronization primitives.

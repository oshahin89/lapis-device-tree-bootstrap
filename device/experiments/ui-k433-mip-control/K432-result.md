# K432 hardware result

The Apple logo appeared, then the display appeared black. The operator
saw no Lock Screen, Home Screen or apps and did not open Safari. iOS did
boot internally. SpringBoard and BackBoard initialized, BackBoard
rendered and submitted, and UIKit processed main-thread touch events
at 227.901 s and later. VBUS polling reported disconnected at 8.094 s,
with no later state edge in the capture.

The complete capture is 4,198,400 bytes, with 2,955,758 decoded bytes,
504 flushes and no wrap. SHA-256
`8c74994a81fc4b36bed15b8d4b900684ab05228a481eb7bb88f6c896571b6e82`.
The full 64 MiB stock boot_a readback and rollback backup independently
matched SHA-256
`93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`
after the capture.

## First stale output

These times are boot-relative. The capture does not timestamp the
operator's observation of the exact logo disappearance. The first
recorded framebuffer output on SID 1 has 116/13,104 nonblack grid
samples and a white center. Early SID 4 scanout memory also shows a
white center. Both the XR source and the BGRA conversion contain
these early whites.

| Time | Swap and XR IOSurface | GPU group/sequence | XR source / converted BGRA / panel backing |
|---|---|---|---|
| 68.228 s | 5, SID 4 | 1/5 | `a27ae6c1 / 63d40847 / 63d40847` |
| 73.853 s | 6, SID 1 | 1/6 | `a27ae6c1 / 63d40847 / 63d40847` |
| 76.057 s | 89, SID 4 | 1/7 | `63bd94c1 / a3a57505 / a3a57505` |
| 78.845 s | 94, SID 1 | 1/34 | `201716de / 23c1cb91 / 23c1cb91` |
| 79.165 s | 95, SID 4 | 1/57 | `18516a55 / 636bd1c3 / 636bd1c3` |
| 82.635 s | 98, SID 1 | 1/78 | `201716de / 23c1cb91 / 23c1cb91` |
| 368.390 s | 1920, SID 1 | 1/11365 | `201716de / 23c1cb91 / 23c1cb91` |

BackBoard commit `78359679` is the first correlation with the
persistent SID 1 tag. The 153-op commit issued 22 inner submissions
before its final batch. That batch had attachments and writeback
mask `07`. The swap wait and later command-buffer fence both returned
success for group 1 sequence 34. The producer sampled `201716de` on
the same SID around completion, matching the XR conversion input.
The grid tag also matched on both sides of the cache witness, with
no seed or group change. Commit `79074284` similarly matches swap 95
on SID 4. These are joined producer and swap observations, not an
exact per-pixel trace through each compositor layer.

Later samples retain the two per-SID tuples. Independent whole XR
buffer samples also plateau at `fa53f13802cd9c05` on SID 1 and
`9369c078635cbe29` on SID 4. Frame 120 on SID 1 has 5,194/13,104
nonblack grid samples, with very dark colors. Its center XR word
`ffff008800ed016c` produces BGRA `ff010000`. Its top sample converts
to black. The persistent visible black screen is consistent with
extremely dark source pixels. The scanout measurement covers backing
memory. It does not observe the panel electrically.

The earliest confirmed live divergence is **the completed
compositor XR output or an upstream input**. Conversion and panel
backing repeat the same content while fences advance. Which
producer draw or input first has incorrect pixels is unresolved.
Commit `78359679` includes RGBA16Float downsample and blur passes
at operations 74–78 and 119–124, aliased input/target resources, and
glass compositing back to XR at 80 and 126. Aliased resources do
not establish same-mip overlap. No startup `content read c` probe
entry was captured. The new probe logs after the map returns and
final fences continued, so the capture provides no evidence that
this pre-consumer map added a live batch boundary. Older post-fence
sample probes remain present in both builds. The live intermediate
tiles in this log have no reference value.

This buffer spent 437.6 ms prequeue (433.1 ms draw encoding and
execution setup) and 0.1 ms queued. Queue and submit lock wait
rounded to 0.0 ms. The fence took 30.2 ms. Those timings explain a
slow transition, with no evidence of a persistent lock or queue
stall. Later BackBoard counters report 1,500 command buffers, 65,742
draws, no reported buffer errors or omissions. The nonfatal
`0x858` event follows swap 94. The earlier startup mapping fault
belongs to the GPU self-test; its recovery group ran 10/10 jobs.
No packed BGR10_XR format or rejection was reported. Both format
115 (RGBA16Float) private inputs and the normal 552 XR presentation
format appear in the trace. Some resources were imported with
normal identifiers. The capture has no complete allocation lifetime
or expected-pixel model for those transient inputs.

## Mip-chain results

The child exited 1 normally. No signal or timeout occurred. Each
case verified a 64×64 RGBA16Float mip 0 upload with exact half values
`0x3800`/ `0x3400` and alpha `0x3c00`, and zero-initialized
32×32 mip 1 and 16×16 mip 2. The per-case results are:

| Resources / command buffers | Mip 1 store | Mip 2 store using explicit LOD 1 | Fresh target using explicit LOD 2 | Mip 0 preservation |
|---|---|---|---|---|
| Same / shared | Final passed | Final passed | Passed | Passed |
| Same / split | Immediate and final passed | Immediate and final passed | Passed | Passed |
| Distinct / shared | Final passed | Lane 0 at (0,0) was `0x0000`, expected `0x3800` | Lane 0 at (0,0) was `0x0000`, expected `0x3800` | Passed |
| Distinct / split | Immediate passed after completion | Lane 0 at (0,0) was `0x0000`, expected `0x3800` | Skipped after mismatch | Skipped after mismatch |

The first standalone mismatch is the second render to mip 2 despite
a matching mip 1 readback in the split case. It occurs with both
shared and split buffers. This supports investigation of explicit
LOD, resource visibility and attachment writes. The original test
cannot select among them: each mip held the same spatial pattern
in the alias variant, so reading mip 0 by mistake could pass.
Distinct mip 0 data were not initialized. The standalone result
does not prove that the live blur pipeline uses the same fetch
instruction or is failing for the same reason.

## Legacy regressions

| Isolated child | Exit | Pixel and control results |
|---|---|---|
| Native control | 0 | Both output formats copied both phases and preserved the other surface. |
| RT2 BGRA | 0 | All required writer and fetch checks passed. |
| RT2 XR | 0 | All required writer and fetch checks passed. |
| Store/DontCare | 1 | BGRA8 split and both XR Store variants matched all four phases and surface isolation. BGRA8 shared mismatched on phase 0; remaining three phases of this variant did not execute. Four DontCare cases completed with undefined contents. |
| Live draw | 0 | Nonzero control and late CPU buffer write matched. |
| Live blit | 0 | Nonzero control and late CPU buffer write matched. |
| Mip chain | 1 | Two distinct-texture cases failed as detailed above. |

No child timed out or received a signal. Across the native and RT2
children the 12 required R32Float writer phases matched exact
`0x3f000000`. The RT2-only optional command remains unsupported.
Defined Store consumer checks matched 12 of 16 intended phases;
one failed and three were skipped. The BGRA8 shared consumer
(SID 1165) returned blue `0x00` at (0,0), expected `0x80`. It
remained zero both after cache invalidation and after GPU copy to
a fresh texture. Both group 2 submissions 10 and 11 completed, and
both reported writeback mask `01`. In this shared-buffer variant
there is no independent producer readback before the consumer.
The defect is observable in the GPU-copy path and may still be
in producer content, producer-to-consumer visibility or the
consumer write. It is independent of the nonzero-mip test setup.

## Comparison and unresolved changes

K431 unplugged froze at the same class of transition and first
repeated XR output near 74.637 s using a 153-op composition and
blur passes. All its Store checks passed. K430 had the same
two-surface progression with different content during the charging
animation. K429 initially reached usable UI, and its trace coverage
ended before the reported later global freeze. Its packed-surface
refusal during Safari-to-Home is absent from both K431 and K432.
K205 and K207 reached Home and Settings for minutes with an older
renderer and root stack. Their GPU binary alone did not recover
the behavior in the K423 control.

K432 is a visible regression and reproduces the upstream repetition
signature. The relative contributions of the new Gallium build
and shader-cache namespace, transfer-related behavior and workload
or timing remain unresolved. In K432 the standalone tests begin
after the dark samples, so their transfers cannot explain initial
black output. K432 mip transfers and normal rendering use different
entry points. The level-zero wrapper and scoped read code need not
be reverted to test the startup probe. The signed K432 Gallium
binary and its cache namespace are held byte-identical in K433.

Relevant implementation paths include `region_ok`,
`hakios_metal_texture_replace_level`, `hakios_metal_texture_read_level`,
`content_begin` and `content_op` in the
staged HakiosMetal adapter; `lapis_gpu_tex_read_level`, `tex_view`,
`default_sampler` and `bind_stage` in the staged Gallium target;
and `va_collect_tex_srcs`/`va_lower_tex` in
`src/panfrost/compiler/pan_nir_lower_tex.c`. The Gallium default
texture view spans all allocated mip levels. Panfrost lowers integer
fetch to Valhall's unfiltered `TEX_FETCH` and packs the explicit LOD
separately from the sampled-texture LOD path. This does not justify
changing the fallback sampler's mip filtering or clamp. The hardware
descriptor packing and resource visibility with this exact stack
remain open.

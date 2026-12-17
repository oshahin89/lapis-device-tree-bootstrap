# K433 hardware result

The operator reached an extremely dim, flickering Lock Screen that
stayed frozen. They could neither unlock nor reach Home. Safari was
never opened. iOS, SpringBoard, BackBoard and GPU composition were
running. UIKit dispatched touches on its main thread from 98.951 s
through at least 404.443 s. This confirms internal input handling;
it does not establish an unlock or an internally completed app transition.

The complete SWEETLOG has 3,501,919 bytes of payload, 492 flushes and no
wrap. The 4,198,400-byte capture SHA-256 is
`5258cdf6cc6a3a4754a2272335bb20d978db0a2596bb730e941b32fa487ca8c2`.
The full 64 MiB stock boot_a partition and stock backup both read back
as `93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`
after collection. The 8.216 s VBUS poll reported disconnected
(status 2), with no later reported edge.

## Hardware pixel tests

Each exact comparison covers every pixel and lane until the first
mismatch. The logged first word or mismatch is at x=0, y=0, lane 0.
The independent test uploaded and verified these RGBA16Float vectors
at (0,0). All patterns add `0x10` to every lane on odd checkerboard
squares. Each shader rotates RGBA to GBAR and writes destination mip 0.

| Requested source LOD | Initialized source RGBA half words | Expected first word after rotation | Actual first word | Inference |
|---|---|---|---|---|
| 0 | `3100 3120 3140 3160` | `0x3120` | `0x3120` | Full output passed. |
| 1 | `3200 3220 3240 3260` | `0x3220` | `0x3120` | First word matches rotated level 0. |
| 2 | `3300 3320 3340 3360` | `0x3320` | `0x3120` | First word matches rotated level 0. |

This is a direct failure between a verified CPU-uploaded source and
a completed GPU draw to destination level 0. The test needs no prior
GPU attachment write, alias or command-buffer handoff. Its mismatch
does not require any of those conditions. Source mip selection at the
first bad pixel is inferred from the distinct contents.

The chain seeds are A0–A2 `3000/3100/3200`, B0–B2
`3300/3400/3500`, and C0–C2 `3600/3700/3800`. Each higher lane
adds `0x20` before rotation. All uploads passed. The alias cases
use only A. Both split cases verified the first write after its
own command buffer. All mip 0 preservation checks passed.

| Resource and command-buffer configuration | Mip 1 write/final, expected `3020` | Mip 2 write/final, expected `3040` | Fresh sample of mip 2, expected `3060` |
|---|---|---|---|
| Same, shared | `3020` final passed | `3020` from A0 | `3020` from A0 |
| Same, split | `3020` immediate and final passed | `3020` immediate and final, from A0 | `3020` from A0 |
| Distinct, shared | `3020` final passed | `3320` from B0 | `3620` from C0 |
| Distinct, split | `3020` immediate and final passed | `3320` immediate and final, from B0 | `3620` from C0 |

Nonzero-level attachment writes are demonstrated: mip 1 held its
expected new value and mip 2 held the rotated wrong source marker
instead of its initialized value. The same first mismatch in all
four runs argues against aliasing or shared submission as a required
condition. It also explains the false passes in K432's undifferentiated
alias patterns.

All eight child processes exited normally. Direct fetch and mip
chain exited 1. Native BGRA/XR copy, RT2 BGRA/XR, Store/DontCare, live
draw and live blit exited 0. There were no signals or timeouts.
Native copy and RT2 reported 12 exact R32Float writer matches and the
defined fetch checks passed. The native copy also passed the
other-surface preservation check for both formats. The live draw and
blit children each matched both a nonzero control and a late CPU write.

| Store variant | Phase 0 | Phase 1 | Phase 2 | Phase 3 |
|---|---|---|---|---|
| BGRA8 split | Pass | Pass | Pass | Pass |
| BGRA8 shared | Pass | Pass | Pass | Pass |
| XR10 split | Pass | Pass | Pass | Pass |
| XR10 shared | Pass | Pass | Pass | Pass |

All 12 previous-surface checks matched. All four DontCare variants
completed, with undefined contents. No Store phase failed or skipped.
K432's single BGRA8 shared mismatch remains an intermittent finding.
Its relation to the deterministic LOD failure is unsupported by this
run. Preserve its regression in subsequent tests.

## Display and compositor handoff

| Boot time | Swap/SID | Completed group/sequence | XR / converted BGRA / panel backing |
|---|---|---|---|
| 66.229 s | 5 / 4 | 1 / 5 | `a27ae6c1 / 63d40847 / 63d40847` |
| 73.797 s | 87 / 4 | 1 / 10 | `44a5e085 / 615009c5 / 615009c5` |
| 75.798 s | 94 / 1 | 1 / 39 | `38fb51fe / 1fb60710 / 898ac896` |
| 76.093 s | 96 / 1 | 1 / 73 | `38fb51fe / 1fb60710 / 898ac896` |
| 77.961 s | 97 / 4 | 1 / 82 | `f3221845 / 845c3305 / 845c3305` |
| 409.706 s | 3470 / 4 | 1 / 6265 | `f3221845 / 845c3305 / 845c3305` |

Swap 87 is the last joined sample before the persistent two-SID
values; producer-only and whole-buffer measurements have independent
cadences. Early whole XR hashes `f3da5054f497cb37` (SID 1 at
73.787 s) and `aab3476a77810b81` (SID 4 at 73.819 s) show content
changes. Later whole XR samples repeat `5c5eb866033594db` on SID 1
and the opaque black `8e78861b3ddf4d83` on SID 4 where measured.
Across 167 joined samples, the 165 same-SID pairs have only three
changes per observation stage, all during startup.

Commit `75429250` produced the same SID 1 XR tag as swap 94. The
renderer spent 321.8 ms prequeue, 16.0 ms queued and 51.4 ms in fence
wait. Reported queue and submit lock waits round to 0.0 ms. The
153-op buffer completed with 23 inner submissions, final writeback
`07`, and no errors or omissions. Commit `77903349` similarly
matches the recurring XR content on SID 4 at swap 97. The nonfatal
`0x858` arrived after swap 94. BackBoard later reports 1,500 command
buffers, 24,553 draws and zero errors or omissions. Its normal
progress continued long after the first repeated XR source.

For SID 1, the converted center pixel on the first stale sample
was `0xff070402`; top and lower samples were `0xff010101`. Every
grid sample was nonblack, mostly extremely dark. SID 4 later
had no nonblack XR grid sample at all. The two recurring images
are consistent with apparent flicker when the display alternates
between them. The trace samples memory and does not measure physical
scan cadence or brightness. SID 1's converted and panel tags
differ; the former hashes layer 0 before composition and the
latter hashes framebuffer backing after composition and copy.
The mismatch alone cannot establish a second copy defect. The
earliest confirmed live defect is already at the XR producer
output or upstream.

The last logged brightness command at startup was DCS 0x51 raw
1235 accepted by the controller, within the 16–4095 hardware range.
BackBoard had requested normal level 1000 and SpringBoard set
panel power on. Much later the log records an off/on transition.
The retained pixels were already extremely dark before scanout.
Physical luminance and tear or flicker cadence remain unmeasured.

## Scope and history

K433's first stale buffer includes blur downsample passes at ops
74–78 and 119–124, same-resource aliases and glass compositing at
80 and 126, like K431 and K432. Offline translation of the local
QuartzCore AIR slice shows the named variable blur and glass
variants use `txl` (filtered sample with explicit LOD), and the
clamp variant uses ordinary `tex`. The variable blur LOD is loaded
from a uniform buffer and sampled through an inline sampler. This
differs from the standalone integer `txf` instruction that is
confirmed bad. It leaves filtered LOD, per-pass texture visibility
and the earlier compositor producers open as live suspects. No
packed BGR10_XR refusal appears in the K433 trace.

The K432 startup map had no recorded `content read c` execution.
K433 had many shader-cache hits before its first stale frame
(250 read, zero compiled near 75.8 s), whereas K432 reported 122
read, 128 compiled near its first stale frame. Allocation identities,
input dimensions, timing and batches also differ. The change from
visually black to a dim Lock Screen therefore does not isolate the
probe as the cause.

K431 reproduced the upstream repetition unplugged. K430 reproduced
it with charging animation; K429 reached usable UI and later
froze, with separate packed-XR refusal around Safari. K220, K222 and
K226 froze in general UI use. Early K205 and K207 reached Home and
Settings for minutes using an older stack. K414 had stable XR hashes
before conversion, and K425 corrected mutable-input coverage without
establishing a global freeze fix. These runs support prioritizing
the first repeated compositor output while keeping individual
pixel-path bugs separate.

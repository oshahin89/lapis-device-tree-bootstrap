# K440 hardware verification

Both captures were independently decoded as complete, unwrapped SWEETLOG
v1 files with a 4,194,304-byte ring, valid fixed-record padding and no
overwritten bytes. Stock restoration was reported and verified by the owner.

| Capture | Bytes | SHA-256 | Payload bytes | Flushes |
|---|---:|---|---:|---:|
| Explicit fetch | 4198400 | `9bb9eac9d553c024eb5fe591fe66a5cd334678c97a25254aa1acc46dcde21ec8` | 3186661 | 412 |
| Presentation | 4198400 | `abab5c285e6e596088c397ffb9b159e506e807069c5bb7dfe87e3df6dde500cb` | 2446689 | 406 |

## Explicit fetch

All eight matrix rows reproduced the K439 split. The four NONE rows
returned `0x3000` with 1024 mismatches, and the four NEAREST rows
returned `0x3400` with zero mismatches. Both slots and both clamp ranges
were represented. All 19 isolated children reached ordinary exit with
no timeout or spawn failure. The centered anchors, three filtered corners,
native copy and Store exited zero.

The untreated original mip-fetch passed only LOD 0 (mask 1, exit 1).
In the raw capture, levels 1 and 2 both returned first-lane `0x3120`
instead of `0x3220` and `0x3320` respectively. The assisted child
reported three complete fetch matches (mask 7, exit 0), using the
original shader body with only the unused sampler declaration and
test-only NEAREST binding.

The original chain reported mask 0 and exit 1. Its final level-2 and
sampled outputs failed in all four layouts. The assisted run passed
all four configurations in the raw stage oracles and retained mask f
with exit 0.

| Chain configuration | Original | NEAREST test binding |
|---|---|---|
| Distinct resources, split | Fail | Pass |
| Distinct resources, batched | Fail | Pass |
| Same resource, different mips, split | Fail | Pass |
| Same resource, different mips, batched | Fail | Pass |

The original distinct split case has an additional early write-1
mismatch that later passes its final-1 comparison. The split readback
changes when values are observed. This transient difference is separate
from the reproducible failure of the final level-2 chain and sample.
The allocator snapshot was create 22, destroy 21, retire 0, tail 39,
recycled 573. No failure slot was filled.

The owner observed dim, flickering, stale output with no visible
swipe response. The fetch capture carries 306 lines with
`SBIconScrollView` as a view and also records Home Screen events.
This is evidence of delivered UI activity while the physical image
remained stale.

## Presentation

The raw samples joined to all four retained surface IDs and their
submitted swap ranges. Every match reported graphics 1 and late 0.

| Phase | SID | Swap range | Matches | Source and CPU-mapped fingerprint |
|---|---:|---|---:|---|
| CPU upper-left | 1194 | 322–339 | 5 | 1465fc05 |
| CPU lower-right | 1195 | 340–357 | 2 | 295f7705 |
| GPU upper-left | 1196 | 358–375 | 1 | 1465fc05 |
| GPU lower-right | 1197 | 376–393 | 2 | 295f7705 |

The owner saw both quadrants twice, after which the stale normal UI
returned. This is a positive physical result for the exercised BGRA
route from both producers. It does not certify XR conversion, normal
Core Animation sequencing, all scanout timing, or brightness. The
presentation data contains no `SBIconScrollView` records and does not
independently establish Home Screen scrolling. The allocator snapshot
was create 4, destroy 3, retire 0, tail 583, recycled 33.

## First incorrect live operation

The complete fetch ring contains 11 named downsample events, 50
variable-blur downsample events, four clamp-downsample events, and 16
glass-background events. The 50 variable-blur events have a wrapper-level
own-target hint. The bounded records include actual destination levels
0–5 and command/swap witnesses, but no candidate variable-blur
same-resource binding can be joined to a specific target mip by the
shared command/op/resource keys in this capture. The named wrapper
hint lacks an exact sampled level/layer, view descriptor or allocation
generation. A flush-trigger op is not necessarily the producer in
that submission.

The physical BGRA controls and the unchanged live symptoms after the
test-only sampler binding make the next discriminator the live
QuartzCore producer and consumer subresources. K441 changes the native
fetch ABI, so test whether that broader correction changes the XR
content around a touch. If the corrected original controls pass and
the visible frame still does not follow UI state, trace one variable
blur consumer and its verified producer before following glass into XR.
Use true view range, allocation/backing identity and generation,
per-pass rectangle, mip/layer, and writeback masks. Sample content only
at legal completion points in a separate calibrated readback run.

# K439 hardware result

Capture size 4,198,400 bytes. SHA-256
`09d414fa1bb23940b1f924c7c58e299f1b0fe281e65265c533d6e34dcd059679`.
SWEETLOG v1, 4,194,304-byte ring, 4,965,408 cumulative bytes, 769 flushes,
771,104 displaced bytes. The header and padding validated. `K439REC1`
retained slots 0–27, including every matrix and terminal outcome row.
Allocator failure slot 28 and spare slots 29–31 were empty. The wrapped
ring cannot establish absence of events outside its retained interval.

## Integer fetch

Every case explicitly requested LOD 1 with expected half word `0x3400`
and used sampler slot 0. The first, center and last words agreed in each
case. The reported mismatch count covers every one of the 1,024 lanes.

| Case | Texture slot | Clamp | Mip mode | Actual | Mismatches | Exit |
|---:|---:|---|---|---|---:|---:|
| 17 | 0 | 0/0 | NONE | 0x3000 | 1024 | 1 |
| 18 | 0 | 0/0 | NEAREST | 0x3400 | 0 | 0 |
| 19 | 0 | 0/2 | NONE | 0x3000 | 1024 | 1 |
| 20 | 0 | 0/2 | NEAREST | 0x3400 | 0 | 0 |
| 21 | 1 | 0/0 | NONE | 0x3000 | 1024 | 1 |
| 22 | 1 | 0/0 | NEAREST | 0x3400 | 0 | 0 |
| 23 | 1 | 0/2 | NONE | 0x3000 | 1024 | 1 |
| 24 | 1 | 0/2 | NEAREST | 0x3400 | 0 | 0 |

Corners 07–11, centered 12 and 16, native control and Store-only exited
0. Original mip-fetch and mip-chain exited 1. No spawn failure, timeout
or signal was recorded. The matrix resolves the effect of mip mode
within these controls. Neither requested clamp range nor texture slot
altered the split. The tests do not expose the sampler's internal LOD
after hardware selection.

## Interactive state and presentation

The owner interacted with Home Screen horizontally and handled a call
while seeing a dim, flickering image. The visible image was described
as alternating between Apple logo and Lock Screen. UIKit records show
`SBIconScrollView` offsets 0, 414, 828 and 1242. The modem log records
ringing at 124 seconds on its own clock, an answer on screen and audio
activation. The nearest fully joined swaps in **log order** bracket the
ring at swaps 522 and 531 (compositor clock 165.950 and 169.205 seconds)
and the answer at swaps 558 and 571 (181.164 and 183.644 seconds). The
modem clock is not aligned with the compositor clock. These are
brackets, not touch-to-photon latency measurements.

There are 119 address records, all sharing one CPU-mapped virtual base
with zero staging and pitch 5120. There are 115 strict joins requiring
unique swap ID, matching surface ID, successful wait and monotonic
wait/source/converted/address timestamps. The last 106 sustain samples
divide 53/53 between two converted/mapped tuples. Both have the
reported `late=0`. Of those, 104 have all unique joins (52 per tuple):

| Surface | XR | Converted | Mapped framebuffer |
|---:|---|---|---|
| 4 | d7db89a7 | 55dceb58 | 607f5c3e |
| 1 | f17be185 | c40a839f | c40a839f |

The other 11 strict joins contain earlier fingerprints. The two stable
XR fingerprints recur around the verified interactive transitions.
The pixel evidence already differs at the XR source of presentation
and persists at the framebuffer mapping. XR/converted/mapped tags
sample pixels and have format, geometry and composition dependencies.
The two tuples have no visual labels. The distinct source and mapped
fingerprints for surface 4 make a calibrated copy test relevant.
A single CPU virtual base reveals neither the current display DMA
address nor completion at the glass. No pixel-luminance or physical
backlight measurement is available. A signaled fence, repeated surface
ID or equal seed cannot establish that the submitted scene is current.

The ring retains 1,515 command summaries matching fence/result/failure/
omission tuple 1/0/0/0 and 155 XR witnesses. For example, swap 522
references surface 1, group 1 sequence 3225 and XR tag f17be185. The
same tag is witnessed on surface 1 by command 165820203. Swap 531
references surface 4, group 1 sequence 3254, XR d7db89a7 and a witness
on command 169038624. That identifies the handoff witnesses near the
ring event. It does not identify the batch's earliest incorrect producer.
No retained observation fixes the first incorrect post-touch draw or
its sampled mip/layer.

## Native allocator

At the retained teardown snapshot, groups created 22, destroyed 21,
retired 0, unallocated tail 36 pages and recycled single-page pool
573 pages. The snapshot alone does not identify the remaining owner.
In the archived K439 kernel, normal destruction releases the group
ring, interface pages and suspend allocations to the pool. Retirement
means firmware did not acknowledge termination, so the slot is
withheld from recycling. It did not occur in the retained snapshot.
`lg_alloc(1)` can reuse the free list; a multi-page allocation uses
only the contiguous bump tail. Even physically adjacent freed pages
in that list are unavailable to the current multi-page allocation
path. Error -4 occurs when allocation of a requested group component
fails. K439 had no retained -4 and cannot identify which K437
allocation failed. The K439 accounting demonstrates pressure on the
multi-page path. It does not establish a leak, explain the earlier
SIGSEGV, or connect allocator pressure to visible output.

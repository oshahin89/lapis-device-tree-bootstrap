# K437 hardware result

The owner's Lock Screen remained extremely dim and flickered with touch.
The interface remained visually incorrect with no meaningful improvement
over K436.

## Capture integrity and isolated processes

Verified 4,198,400 bytes and SHA-256
`30344de40ef0cfc319485f6d23b1bfc3e23f58fa092bf49de2feb7bcbf509026`.
SWEETLOG v1 contains a complete 4,194,304-byte ring after its 4,096-byte
header. The cumulative payload is 4,859,485 bytes over 781 flushes.
The ring wrapped once, displacing 665,181 earlier bytes. The retained
window contains all 25 starts and matching normal exits in expected
order. It contains no isolated timeout, wait error or signal. Early
boot and the earliest GPU lifecycle events can fall outside the window.

| Case | Exit | Retained result |
|---|---:|---|
| 12 | 0 | Centered constant LOD 1, 3400, 0/1024 wrong |
| 13 | 0 | Centered runtime LOD 0, 3000, 0/1024 wrong |
| 14 | 0 | Centered runtime LOD 1, 3400, 0/1024 wrong |
| 15 | 0 | Centered runtime LOD 2, 3800, 0/1024 wrong |
| 16 | 0 | Centered filtered LOD 1.5, 3600, 0/1024 wrong |
| Native | 0 | BGRA8 and XR10 nonzero copy and preservation passed |
| RT2 BGRA | 0 | Defined calibrated controls passed. Optional lone RT2 remained unvalidated |
| RT2 XR | 0 | Defined calibrated controls passed |
| Store | 0 | 16/16 defined consumer reads passed, four per format and split/shared pairing. DontCare is undefined |
| Live draw | 0 | Nonzero control and late CPU update passed |
| Live blit | 0 | Nonzero control and late CPU update passed |
| Mip fetch | 1 | Verified uploads. Expected 3120/3220/3320, observed 3120/3120/3120 |
| Mip chain | 1 | L1 3020 correct. L2 expected 3040, aliased 3020 and distinct 3320. Final read expected 3060, aliased 3020 and distinct 3620. Shared and split agreed |
| 00 | 0 | Default slot 0 LOD 0, 3000 |
| 01 | 1 | Default slot 0 LOD 1, 3000 instead of 3400 |
| 02 | 1 | Default slot 0 LOD 2, 3000 instead of 3800 |
| 03 | 1 | Default slot 1 LOD 1, 3000 instead of 3400 |
| 04 | 1 | Default slot 1 LOD 2, 3000 instead of 3800 |
| 05 | 0 | Permissive slot 0 LOD 1, 3400 |
| 06 | 0 | Permissive slot 0 LOD 2, 3800 |
| 07 | 1 | CSF group allocation failure before pipeline setup |
| 08 | 1 | CSF group allocation failure before pipeline setup |
| 09 | 1 | CSF group allocation failure before pipeline setup |
| 10 | 1 | CSF group allocation failure before pipeline setup |
| 11 | 1 | CSF group allocation failure before pipeline setup |

All 5,120 centered lanes matched. All four incorrect default nonzero
integer cases had 1,024 incorrect lanes each. Cases 07–11 have no pixel
assertions. The preliminary results agree at their stated scope. The
qualifications are the wrapped capture, the optional lone RT2 control,
and the distinction between centered passes and untested corner cases.
BGRA8 shared Store passed this boot. Keep the intermittent issue separate.
K436's SIGSEGV came after a link message and before a usable checkpoint.
K437's five failures have an earlier explicit group error and normal exits.

## CSF group allocation

Each failure opens the GPU client, gets VM 2 and reaches group create.
`lapis_gpu_group_create` returns internal `-4` when one or more of
the ring, input, output, sync, suspend or protected suspend pages cannot
be allocated from the native GPU pool. The source returns `-2` for
no group slot, `-5` for mapping failure and `-6` for a group or queue
start ACK timeout. The log's `-4` therefore locates the failure before
group firmware start and queue submission. The user client maps it
to `kIOReturnNoMemory`. The DRM bridge maps that to `ENOMEM`, Mesa
context creation unwinds, and the Metal device initializer returns nil.

The local kernel pool is 4 MiB. Panfrost requests a 64 KiB contiguous
group ring. `lg_alloc` uses recycled pages for one-page requests
and the monotonic pool cursor for multi-page requests. Successful
group teardown returns even multi-page ranges as individual entries.
Consequently repeated group creation drains the contiguous tail even
with correct recycling for single pages. VM 2 is reused across failed
attempts, consistent with VM teardown. The log lacks allocation
counters, the first failed sub-allocation, and per-client destruction
events. The source proves the multi-page reuse defect. The hardware
log proves a pool request failed, with multi-page tail exhaustion
the leading explanation. Exact pool accounting and cleanup timing
remain to be measured. A firmware slot-limit or start-ACK failure would
produce a different return code.

Panfrost's explicit context teardown waits for work and destroys the
tiler heap and group, then drops BO references. The DRM bridge holds
a process-global IOKit connection and duplicates a dummy fd. Closing
that fd does not close the IOKit connection. XNU's default client-death
path calls `clientClose`. The Lapis implementation terminates owned
groups, unmaps buffer bindings, releases memory descriptors and
IOSurface retains, drops owned heaps, then destroys VMs and page
tables. A group with a failed terminate ACK is deliberately retired
with its pages retained. These are source paths. The stock capture
does not expose a per-process close/retain ledger or quantify deferred
cleanup. A bounded lifecycle variant should log anonymous client
generation, group/VM create and close, requested pages by allocation
kind, tail and recycled pages, terminate ACK and group/VM/BO release
counts before attempting any allocator change. A same-process replay
for the earlier SIGSEGV remains a separate test.

## Live producer and display correlation

The retained log has 166 touch dispatches and hit paths through Home
and Dock. It contains continued SpringBoard and BackBoard output with
no observed exit of either in the retained window. Before the first
retained touch at 98.617078 s, full XR hashes already show black SID 1
and a dark colored SID 3. The 426 sampled swap records include 213
of SID 1 with tag f3221845 and 203 of SID 3 with tag 9d6cc510.
Full XR samples show center raw RGBA words ffff000000000000 for the
black surface and ffff019702c70443 for the dim surface. Earlier
transient frames contain brighter values. The 425 sampled swap waits
all returned success. The 9,079 parsed command summaries all reported
successful completion with zero recorded omissions. These counts
describe retained sampled records.

At 110.314363 s the same commit appears in the completed producer,
XR read and presenter records. SID 1 carries f3221845 throughout.
Swap 192 awaited group 1 seq 424 and kept the tag. Shortly before
the 998.769697 s touch sequence, low-work commits alternate SID 1 and
3. Event 272 at 998.885271 s reaches Home. The next retained work-heavy
commit starts at 998.913687 s, about 28.4 ms later, with 135 ops and
19 submits. Subsequent high-work commits alternate the two target
surfaces. Commit 999.521473 s has 15 submits, completes and samples
SID 1 with the same dark tag seen before the gesture. That is the
earliest retained work-heavy follow-up in this gesture window with an
explicit XR content witness. There is no unique UIKit-to-QuartzCore
transaction ID or per-frame pixel capture that would identify the
first causally incorrect redraw.

The visible flicker is consistent with alternating pre-conversion
dark and black contents. The log establishes bad source contents
upstream of conversion/presentation and excludes a purely panel-only
account for those source pixels. It does not establish the exact
timing of visible flicker or exclude a second presentation issue.
Brightness properties report fade policy and minimum values.
No photometric measurement or matched per-frame panel drive record
establishes actual panel luminance. Pixel brightness and panel
brightness remain separate measurements.

In the 78.469859 s commit, batches 5–8 write levels 0–3 of the same
RGBA16Float resource. A second chain reaches level 4. Shader labels
show initial downsample, variable-blur and glass passes; the glass
operation can trigger an earlier batch's submit. The log has no
effective source mip/layer or calibrated intermediate pixels. The
XR buffer is the earliest directly witnessed wrong live stage in
this capture. Mip-0 selection, stale same-resource streaming and
resource-level discard are candidate earlier edges. Prioritize a
trace-only capture of the first exact subresource edge, followed by
an independently calibrated pixel run with identical coordinates
and attachment actions. The verified centered controls justify
testing that live topology instead of changing global sampling.

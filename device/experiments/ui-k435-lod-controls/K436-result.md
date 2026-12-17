# K436 mobile-only hardware capture

Independently verified the attached 4,198,400-byte SWEETLOG SHA-256
`ba0c9bb2f41a335b261860d4d0a1d122966886778cd4182ac9feab754f388c15`.
Valid SWEETLOG v1, 3,136,892 payload bytes, 444 flushes, not wrapped.
Original private bytes remain local; only aggregates are published.
The owner reported successful mobile-only installation and return to Android,
with a full stock readback matching SHA-256
`93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`.
This turn did not contact or write the handset. Visually: very dim Lock
Screen, persistent flickering and no visible touch response or usable Home.

| Isolated child | Result | Validation |
|---|---|---|
| Native | exit 0 | Nonzero BGRA8 and XR10 copies pass |
| RT2 BGRA | exit 0 | RT0/hole/dense calibrated controls pass; informational lone RT2 raw fails (00000000 vs 3f000000) |
| RT2 XR | exit 0 | RT0/hole/dense calibrated controls pass |
| Store | exit 0 | 16/16 Store reads (BGRA8 and XR10, each shared and split; all four phases); all four DontCare controls completed, with undefined contents not asserted; intermittent BGRA8 same-buffer case remains open |
| Live draw | exit 0 | Two positive/late-input matches |
| Live blit | exit 0 | Two positive/late-input matches |
| Mip fetch | exit 1 | CPU uploads 3100/3200/3300 verified; wanted 3120/3220/3320, got 3120/3120/3120 |
| Mip chain | exit 1 | Level 1=3020; level 2 wanted 3040, got 3020 aliased and 3320 distinct. Final read wanted 3060, got 3020 aliased and 3620 distinct. Shared and split agreed; mip 0 preserved. |
| LOD controls | SIGSEGV (11) | CPU source levels 3000/3400/3800 all pass. Slot 0 default, integer LOD 0: first/center/last 3000/3000/3000 and all lanes pass. Slot 0 default integer LOD 1 expected 3400, but no observed readback or validation. The next 15 cases never began, including all five centered controls. |

No isolated timeout. A process exit code only summarizes its defined assertions;
BGRA's informational lone-RT2 probe is not counted as successful if its raw
validation fails.

## Crash boundary

The prior case completed readback and validation. Child 376 announced the
second case and HakiosMetal reported the RGBA16Float (format 115) VS/FS link.
That message is **inside** pipeline creation and does not prove its return.
The subsequent corpus notification failed; no user fault address, faulting
PC, thread state, or backtrace for this child appears in SWEETLOG. The
kernel-shaped address after the termination reason is not the user PC
(and occurs on other process deaths). No second-case checkpoints establish
return from pipeline creation, command/pass setup, resource and UBO bindings,
submission, fence, or pixel readback. There is no matching new fatal GPU
fault, but the absence of an explicit fault record cannot locate a CPU or GPU
bug. K435 finished the same LOD sequence. K427's different monolithic test
also died after a pipeline link, but the operation and unavailable PC do not
establish the same cause. Isolate each case while collecting checkpoints;
fresh-process success leaves cross-case lifetime/reuse as a separate test.

## Live compositor, independent of the isolated crash

- The capture has 2,135 parsed native command completion summaries:
  fence 1, result 0, no recorded command failure or omitted draw. There are
  125 detailed successful submits and 111 successful swap-wait records.
  Startup AS2 and later nonfatal 858 faults occurred; neither is a proven
  explanation for K436's LOD child SIGSEGV or the live freeze.
- UIKit logged 65 sendEvent entries and hit paths through SBHomeScreenView
  before and after multiple gestures. SpringBoard and BackBoard records
  remained on PIDs 34 and 38 respectively; no exit/relaunch of either was
  established. Duplicate Wi-Fi client cleanup callbacks are not process
  exit witnesses. One boot/root-switch sequence was identified.
- Presented samples around frame 150–152 alternated a near-black frame
  (center ff050302) with a black frame (center ff000000); repeat producer
  witnesses showed SID 1 / f3221845 and SID 4 / d214b9da 94 times each.
  Strict sequence joins confirmed matching producer/presenter fingerprints
  at swaps 6, 102 and 131. All 87 scoped cache pairs were equal. That does
  not establish the first wrong producer, but makes a final-display-only
  failure unlikely. Panel commands are not luminance measurements.
- A candidate live dependency chain contains `downsample_4_frag_lph`
  into 180x78 RGBA16Float, `variable_blur_clamp_downsample_frag_lph` and
  multiple downsample draws into 108x56 RGBA16Float, then
  `glass_background_cr_lph` into 1242x2688 format 552. Native trace flags
  render-target object reuse; exact mip/layer overlap and *correctness*
  of those intermediate values remain unknown. Link producer and consumer
  by actual subresource, load/store action, submit/fence and bounded
  independent nonzero samples before changing format, descriptors or waits.

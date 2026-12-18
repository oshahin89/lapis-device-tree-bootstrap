# K450 pre-build investigation design

## Evidence and decision

Use hardware-verified K449 Allocator as the isolated allocator candidate.
Use K449 Late as the passive live comparison, preserving the old-vs-new
allocator distinction. No image should be packaged until the offline
instrumentation and oracle are reviewed against the actual archived
sources. No physical testing is authorized in this planning step.

Ranked hypotheses:

1. **Completion/visibility or resource lifetime**, high priority:
   old upload values survive even Clear, some failures follow 64-byte
   horizontal boundaries, source audit finds incarnation ambiguity and
   unconfirmed-clean success. Exact GPU backing contents and CPU read
   visibility are missing; neither is proven responsible.
2. **Attachment preload/resolve or fragment execution/writeback**,
   high priority: whole-seed retention, raw-shader failure, partial
   old seed within predicted native tiles. Need actual FBD, tile
   bounds and independent GPU observer. Existing mask/fence prints
   cannot prove actual store.
3. **Live input visibility and producer content**, high priority:
   op28 has full intended interior coverage and nonzero source rows;
   op38–40 has exact dependency with unobserved 64×192 edge and zero
   output. Need matched input/output source coordinates and GPU
   observation before CPU map. Live stale sampled XR makes this
   relevant independently of isolated tests.
4. **Shader arithmetic/control flow**, lower priority: original
   identical ISA passes/fails, raw sample also fails, all changed
   pixels pass. A condition-specific execution issue remains possible;
   shader change is premature. No live nonfinite dependency established.
5. **Panel and scanout**, separate: high DCS while black and stable
   sampled XR content; K440 calibrated CPU/GPU BGRA patterns appeared.
   XR-specific and physical presentation still require observation.

## Minimal adaptive isolated matrix

Predeclare exact per-pixel sentinels, source and expected output. Baseline
192×192 RGBA16Float with original indexed geometry, RT0 mask f and RT1
mask0, exact Isrc AIR and sampler. Test case2 uniform positive infinity
with finite alpha, expected (0,0,0,3c00) everywhere, seed (3000)^4.
Test case16 original mixed stripes expected half oracle from
`audit-k449.py`, preupload (3000)^4, clear (3600)^4. No NaN-based oracle
for the primary test; the raw control can allow documented NaN payload
canonicalization as before. Preserve K441 renderer and K449 pool
candidate. Record each separately with full compressed mask and pixel
data and retained status even if log wraps.

| Phase | Runs / variation | Discrimination |
|---|---|---|
| A | isolated fresh process sequence 2,16,2,16,16,2; six independent group lifetimes, controlled order and identical resources per case | Reproduce complete/partial old values, separate first-use and schedule. Exact same input/shader/geometry. |
| B | in each of two children repeat case2 then case16 with fresh resources (one child) and deliberately reused same resources (other); reset known upload and wait before each draw. Preserve source contents, target geometry, pipeline, group and per-draw submission pattern | Compare same-group repeated first/late, isolate reuse. Record actual BO alloc generation and data upload. |
| C | first reproducible failing configuration, plus matched constant-output shader with same geometry/RT state and clear-only control (no fragment draw; full known clear must be independently visible) | A failure surviving constant/clear discriminates from sanitizer or coverage. If prerequisites pass, diagnostic-only raw sample with finite input tests texture sampling. |
| D | only if failure repeats: identical original draw, one-variable geometry (one fullscreen triangle instead of original quad geometry, then scissor shifted 8 px with preserved border), second RT removed in separate test; clear/load sentinel comparisons keep all other variables identical | Determine whether boundaries follow primitive coverage, address/stride, attachment layout or old content. On repeat choose 200×192 with exact same calibrated per-pixel region and newly verified row pitch to distinguish logical coordinate vs address alignment. |

Phases A–B are the initial repeat matrix. C–D are conditional
follow-ups, not an indiscriminate 20+ case sweep. If order/lifetime
does not reproduce the defect, report it explicitly and retain the
identical passive baseline. For each failing run use exact Valhall
program hash, variant/cache hit, bound descriptor/offset, BO handle,
GPU VA, allocation generation, mapper identity, group incarnation,
sequence, heap/chunk mapping and page ownership. Capture actual
FBD/RT words decoded with arch11 pack definitions, tile size, bbox,
modifier, pitches, tile preload/resolve/discard decisions,
TEM pointer/stride, shader address, blend pointer, per-stage submit
status and firmware fault flags. Guard snapshots with hard count
and per-run retained counters. Verify debug packet unpacking against
host pack fields before hardware build.

### Independent content observers

Passive fixture matrix first, no extra flushes/waits beyond existing
test transfer. Separate instrumented follow-up on the repeatable
failure: GPU observer before the first CPU map of the target, using
calibrated compute/native buffer copy into a fresh linear storage
buffer with its own distinct sentinels, followed by CPU map of both
regions. Validate observer against CPU-uploaded known control before
using it. It must not use the same suspect fragment path; record
barriers and submission sequences that observation introduces.
Second CPU map and scoped mapped-range invalidate are distinct
diagnostic variants only. Compare target's GPU observer and CPU
readback with old upload, clear sentinel and oracle.

- GPU observer expected, CPU old: CPU visibility/mapping candidate.
- GPU observer and CPU both old: GPU producer, storage visibility or
  observer ordering candidate; clear-only/constant and actual FBD
  distinguish further.
- GPU observer changes outcome: observation perturbs scheduling;
  keep original run as comparison.
- Actual attempted writeback and GPU old bytes with confirmed completion
  require address generation and visibility evidence before correction.

Instrument `lg_done_seen` and `lg_l2_clean_locked` decisions without
changing policy: group incarnation, previous cleaned sequence and
incarnation, observed sync, clean requested/confirmed/duration, raw IRQ,
fatal/status. Retain per-fixture counts including skipped clean at
equal sequence for different incarnation, unconfirmed clean, submission
and wait failures. Correlate with exact draw/BO. Do not automatically
clean, change timeout or propagate new error during this baseline.
A later narrowly scoped correction requires an observed matching defect
and A/B tests. Host test for equal-sequence/timeout model
(`test-completion-model.py`) demonstrates the source-level ambiguity
without asserting hardware failure.

## Live passive and active variants

Passive trace only: continue latest writer generation and exact
swap joins for SID1/SID4 through first Lock Screen, unlock, Home,
Settings and Control Center. Capture sampled XR/content and converted
mapped witnesses as existing; bound per gesture and record actual
UI state, time/command, attachment identities, submit members and
fence. Keep full image and cache state otherwise matched. Retain
first incident, per-phase result slots and dropped-record counters
within existing SWEETLOG header/ring. No new partition region.

Separate active variant: focus on the observed Isrc→Ccl chain
around a late touch-triggered scene, select by shader and actual
dependency, not fixed command number. On original Isrc op28 analogue,
reconstruct actual quad from captured buffers before selecting probes.
Sample source texels (including linear footprints when applicable)
that map into checked destination locations, with actual source
coordinates and independent decoded half oracle. Compare pre/post
on covered and untouched pixels. Where possible collect GPU observer
before CPU read and log resulting extra waits/flushes. Small intermediate
64×192 must be captured in full before/after op38, after op39, and
exactly at op40 input, removing the prior <128 width exclusion only
for selected candidate. Reserve a distinct readback budget for op40
and consumer glass attachment. Record clamped UV rect and actual
source/dest subresource. Capture downstream BO44-like mip writes and
the glass input descriptor/selected mip plus XR target before/after
actual scissor and presentation handoff. Never infer selected mip
from wrapper range. If source expected content is genuinely transparent,
explain with matched oracle, then select earlier changed edge.

Keep normal brightness policy, log requested and accepted DBV and
power around each exact gesture window so owner-observed flicker can
be correlated where timestamps are available. Keep brightness data
separate from render-content values.

## Offline validation gate

Before any K450 packaging: archive exact source/build/component IDs,
verify all existing K449 input image hashes, preserve persistent caches
and unrelated uncommitted state. Validate private capture input hashes,
all 38 maps, every pixel oracle and all actual selected code joins;
compile instrumentation with strict bounds/format checks, host
synthetic FBD pack/unpack and group-incarnation test, simulate ring
wrap and omitted-record accounting, test retained records and
mobile collection compatibility. Check targeted native regressions
including original integer mip fetch/mip chain, rebased views,
spatial filtered chain, centered/fractional LOD, Store, MRT, native
copy, original finite and raw replay as applicable to changed code.
Compare component inventories against K449, build and verify artifacts
only after the plan's implementation and validation. Preserve modem,
Android tail, CPU fallback and K441–K444 corrections.

Current stopping point: consolidated audit and proposed discriminating
plan only. K449 Allocator remains installed in Android per owner.
No routine stock restoration. When a future verified image exists use
existing `--from-sha256` workflow with full current image hash and
known receipt, exact target hash, dry-run, separate interactive
confirmation, independent boot_a partition readback and manual reboot.
Stock restoration on failure and independent fastboot recovery remain
available; never touch boot_b.

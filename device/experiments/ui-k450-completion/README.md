# K450 completion and provenance diagnostics

Read [approved K450 plan](../ui-k449-provenance/K450-plan.md),
[cache mechanism](../shader-cache/README.md) and [checkpoint](CHECKPOINT.md).
The owner requested automated cold persistent cache initialization and
independent diagnostic variants. No production correction or automatic
device action.

## Isolated implementation and gate

Eight isolated children, ten unique retained run IDs. Phase A cases
2,16,2,16,16,2. Phase B fresh resources in one device/group for case2 then
case16, reused source/destination/aux/arena in another independent
device/group with same input and upload operations. Shader and full-screen
indexed geometry are archived K449 originals. Original per-source/target
formats, Load/Clear, attachment write masks, quad indices and seed values
verified. Only process schedule/resource retention and diagnostics differ.
Full compressed map and pixel records keyed by unique run ID and original
case reported in K450 RUN.

Kernel completion code is instrumented in the actual archived functions.
Unique group incarnations and previous cleaned incarnation tracked only
for observation. The actual lg_done_seen conditions, lg_cleaned_seq update,
cache command and timeout returns remain the old policy. Record IRQ,
duration, requested/skipped/confirmed status, stale-incarnation skip,
fatal/status and control-page/group/submit identities. Slots 25–26
reserved for aggregate completion/first anomaly. Actual K449 native
functions compiled with mocked hardware registers in host test; confirmed
IRQ, reused equal seq, unconfirmed IRQ, sequence wrap, fatal/timeout/no
group, concurrent groups passed. The hypothetical later correction would
scope cleaned sequence to active incarnation, update only on confirmed
clean, and return a distinct failure for unconfirmed completion. Require
hardware contradiction first and separate A/B validation.

Actual Valhall FBD/RT packed words emitted from pan_csf.c after
pan_emit_fbd; fixture scope also logs CS stream, sync, result, BO handle,
generation, VA, CPU map, modifier, mip/layer, writeback base/pitch,
preload/discard/clear, bounds and masks. No GPU observer, additional wait
or transfer in Isolated. The prior native LOD values remain in ring;
slots 25–26 allocated to completion evidence. Native archived CSF source
recompiled byte-for-byte against deployed K448/K449 object before staged
replacement. Actual generated v11 pack/unpack host test passes. Existing
code-generated decoder prints shift-count warnings for constant 64-bit masks;
conditional mask path and round-trip validated. FBD/RT record omission
explicitly logged; old native draw/cache state tracing remains active.
The final native Gallium signed identity is recorded in ARTIFACTS.md.

Offline validation: K450 helper/boot ordering, staged completion,
FBD descriptor round-trip, actual K450 view constructor, K444 spatial
oracle, K441 native compiler table7 and filtered/MRT/v12 invariance,
mobile 19 scenarios, K439 retained-record bounds, original K448 maps
and K449 38 maps / 2,801,664 independent lanes / exact live geometry.
The native test initially lacked its archived lowering source/header;
copied exact archived inputs and reran successfully. Old view test
needed an observational witness stub, with actual constructor unchanged.
Off-device validation does not establish actual physical writeback,
cache initialization or GPU visibility. Conditional C/D controls and
separate GPU observer are deferred until repeated A/B captures establish
a reproducible configuration. No observer in the primary image.

Isolated image was built, signed, verified and packaged. Exact hashes
and components in [manifest](ARTIFACTS.md); [mobile](ISOLATED-MOBILE.md).
No changes to installed device. Current image remains K449 Allocator
unless owner runs a new manual test.

## Live variants — delivered

Passive and Active keep the old K449 allocator and identical live
kernel and shared Gallium. Six relative 30-second windows begin with
the first qualifying compositor command, instead of fixed absolute boot
times (cold startup may be slower). Preserve original accepted writer,
sample/newest generation and swap joins; first stable fingerprint
incident and bounded per-phase counters in slots0–5, final phase SID
records in slots6–7, earlier phases in slots8–17. Record old fixed view
slot competition as a possible omission; phase summaries reemit on
phase changes. Read-only BackBoard brightness sysctls sample actual
kernel shown/raw/power/auto/lux/user and selected gesture timestamps;
existing DCS logging preserved. A diagnostic trylock counts dropped
samples without waiting for another renderer thread. No added GPU
transfer or forced pass split in Passive.

Active replaces the former generic readback budget with one selected
late chain. The selector requires exact Isrc vertex/fragment family,
two same-resource/same-base-mip-and-layer producers of a small FP16
input consumed by Ccl, no intervening same-subresource writer, actual
later mip-target draws and glass consumer binding the same resource.
A preceding larger indexed XR Isrc draw with matching source resource
is a separately identified probe, not presumed to feed Ccl. Actual
CPU vertex/matrix/UV and index arenas yield covered pixels and untouched
corners where supported, four actual source footprint values and
destination before/after. Independent oracle checks native sampler,
captured geometry, actual source view and ideal nearest/linear half
output. GPU interpolation precision and CPU-vs-GPU input visibility
remain independent uncertainties. No oracle for unsupported geometry;
emit explicit omission. Full small 64x192 texture capture includes
before first writer, after both writers, and actual input to Ccl.
Independent Ccl output, up to five produced mip levels, up to six
glass input view levels and XR target scissor before/after. Exact view
range and CPU-requested LOD logged; no claim of effective sampled mip
from range alone. Bounded compressed image records have per-payload
FNV and exact offsets; sparse large regions labeled full=0; explicit
budget omissions and retained chain status. Observation-induced
submissions/duration logged. These extra CPU transfers can split or
synchronize passes. Old uninstrumented/pure passive comparison
remains essential.

Host tests exercise actual staged selector and mock readback including
four complete 64x192 payloads, 128x320 output and all 18 compressed
records, actual phase/drop behavior, independent nearest/linear oracle
and malformed/corrupt payload rejection. Native Cold helper/witness
ordering tested statically and host transactions; real ramfs behavior,
snapshot persistence, sandbox marker access and actual GPU output remain
hardware questions. Run audit-k450.py CAPTURE --sha256 SHA for each
returned private capture. It independently checks cold markers, run-ID
oracles, retained records, active payload integrity, pixel counts,
native probe geometry/descriptor joins and matched source footprints
where available. If capture omits a selected chain or data, report that
explicitly. Current highest-value hardware sequence is Isolated ->
Passive -> Active using verified direct transitions. Preserve current
state until owner tests. Conditional controls and independent native
GPU observer remain a separate targeted follow-up after repeatability
evidence; no test-only compute observer was included in these images.

All three packages built and offline gates passed. Source/component
identities and complete sizes/hashes in [manifest](ARTIFACTS.md).
[Isolated](ISOLATED-MOBILE.md), [Passive](PASSIVE-MOBILE.md),
[Active](ACTIVE-MOBILE.md) mobile reconstruction, SHA verification,
direct dry-run/interactive flash and independent readback/collection.
No hardware flash or reboot by Codex. Future cache mode repacking
documented in [cache policy](../shader-cache/README.md).

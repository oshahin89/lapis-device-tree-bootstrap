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

## Live variants

Passive and Active use the old allocator, exact K449 Late/Active
baselines and the same shared K450 Gallium/cache mechanism. Pending
Active implementation/validation and delivery pending; see checkpoint.

Passive delivered: six 30s windows from first qualifying compositor command, existing accepted writer and swap joins, first repeated sparse fingerprint and phase sample/gen-match counters. Read-only brightness level/auto/power/shown/raw/lux/cap/offset linked to selected commands and sampled phase. A separate diagnostic trylock drops samples rather than waiting. No added GPU transfers. Actual display and cold state pending.

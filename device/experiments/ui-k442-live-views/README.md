# K442 live sampler-view and filtered-path diagnostics

[K441 hardware verification](K441-result.md) validates the production
TEX_FETCH correction and all 19 original outcomes. The normal
display remains stale. K442 keeps the exact K441 table-7 lowering
and descriptor construction, and adds bounded observation and
calibrated controls. No production rendering correction is inferred
from these new diagnostics.

## Live observation

The Valhall 11 command-stream update records actual fragment
sampler views, selected by the existing adapter's bounded live
content-context windows. The log key is the adapter command/op
identity already carried by load/store, discard, batch, submission
and fence records. It reports resource and sampler-view pointers,
BO handle and the driver's BO allocation sequence, view mip and
layer ranges, format, the source descriptor payload address and
texture backing address. It reports each active color attachment's
resource, BO generation, level and layers. It also records the
scissor and current clear/resolve/draw masks and the bound application
sampler slots and their filter/clamp/bias state. These are observations
at shader-state update; final writeback still requires the existing
batch record. The source BO and the descriptor payload address have
different roles. The view ranges are the actual Gallium ranges for
the 2D textures being investigated. They do not establish the
runtime level a variable-coordinate or fractional sample selects.

The DRM helper allows tracing only BackBoard's already-selected
content contexts. No extra GPU waits, readbacks, pass splits,
resource copies, or synchronization were inserted in those
contexts. The first window has a budget of 24 qualifying view
records and the later window a separate budget of 72. Ordinary
single-level unaliased inputs are skipped. Slots 0–3 retain up to
two ordinary multi-mip/view candidates and two shared-BO candidates
from the first window; slots 4–7 do likewise for the later window.
Rows keep command/op, slot, source BO generation and range, and
same-BO target mask. Full destination identity, state and detailed
sampler data remain in the ordinary ring, so a wrapped capture can
lose some joins. Shared BO identity is a narrower witness than
wrapper equality but does not prove overlapping subresources.
Sequence identity is not equivalent to a completed fence or correct
pixels. The auditor joins only matching command/op records and
rejects a target slot with multiple observed identities.
The actual shader-computed LOD and the first incorrect live pixel
remain a subsequent calibrated measurement.

## Independent calibrated controls

The observed variable-blur interface motivated original 13-tap,
FP16 filtered fixtures with texture index 3, inline sampler index 1
and a runtime float source level at UBO 1 offset zero. Existing
normalized-coordinate near and linear sampler encodings are reused.
The synthetic weights are center 4 and twelve neighbors 1, normalized
by 16. Uniform input colors make the expected result independent of
the test coordinates and allow exact independent half-word
expectations. This reproduces the binding/LOD class of the observed
shader with deliberately simple values. It is not the proprietary
QuartzCore source, its complete constants, or its actual per-layer
spatial weighting.

The first new isolated process tests rebased two-mip views on a
2D texture and on slice 1 of a 2D array. The other array slice uses
a different sentinel. Each view is sampled at explicit LOD 0, 1,
and 0.5 with expected 0x3400, 0x3800 and 0x3600. All lanes are
compared. A missing view or wrong view dimensions fails the relevant
mask bits.

The second new process tests a GPU-filtered mip producer followed
by a partial write into mip 2. The consumer uses a distinct
one-level view of the produced mip. The eight combinations vary
same/distinct resources, split/batched command buffers,
Load/DontCare. The source level 0 and produced level 1 must retain
the exact 0x3400 sentinel. The scissored destination must match
0x3400. In Load cases, the untouched region must retain 0x3800;
in DontCare cases its contents are undefined. The GPU work is
done before the pixel comparisons and the batched cases do not
add between-pass readbacks. A failure here is independently
actionable, including setup/view refusal. Existing original
mip, centered/fractional, native XR/BGRA, Store and MRT controls
run as before. The eight K441 matrix modes remain callable outside
the automatic schedule to free the fixed live-witness slots.
The live renderer's normal shader programs remain intact.

K442 retention uses slots 8–20 for 13 isolated terminal statuses,
27–28 for allocator, 29 for rebased control (expected 0x3f), 30 for
filtered chain (expected 0xff) and 31 for the build marker. The
original fetch and chain masks are in the ordinary ring. The
new controls use different diagnostic processes from BackBoard,
so the live trace itself remains free of readbacks. They temporarily
consume some GPU scheduling capacity during startup.

## Verified build

The relink reproduced K441's raw Gallium byte-for-byte before
replacing only the Valhall command-stream and DRM trace objects.
The K441 native lowering archive and table-7 header are reused.
The adapter rebuilt identically. Packaging checks all 96 APFS
entries and finds changes only to `/bin/lapis_content_test` and
`/lib/liblapis_gallium.dylib`. The kernel, boot configuration,
ADT, firmware and Android tail are unchanged. The Mach-O relink
uses a fresh UUID for compiled shader cache compatibility.

The offline native harness verifies 13 filtered instructions for
each new fixture and table-3 texture-3/sampler-1 handles; the
independent half-float oracle covers all uniform expectations.
The retention and R32 oracle regressions passed, including
reconstruction of the uncompressed image from both archive
formats. Existing native K441 compiler and hardware tests are
preserved. K442 hardware execution has not yet been verified.

If the controls pass while live output remains stale, select the
first joined live blur operation with a real source/destination
view witness, identify the actual UBO source-level value, and
measure the earliest incorrect intermediate in a separate
readback variant. The present image does not instrument runtime
shader LOD or perform intrusive live readback. The standalone
calibrated XR existing controls remain available; this run does
not replicate the entire glass-background computation.

[Mobile instructions](mobile.md).

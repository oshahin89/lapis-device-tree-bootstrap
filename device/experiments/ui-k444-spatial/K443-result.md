# K443 hardware and spatial oracle verification

Independently verified capture 4,198,400 bytes, SHA-256
`3dd0e68e1978086ce1b8914502be7df46a896221fc2de4460d11e5c6755507de`.
SWEETLOG v1, 4,194,304-byte ring, 3,728,720 cumulative bytes,
430 flushes, zero overwritten bytes. All 16 child outcome rows
are present; 13 exits zero, two exits one, one SIGSEGV.
Allocator snapshot 19 creates, 18 destroys, zero retired,
131 tail pages and 483 recycled pages. No failure slot.

Original unassisted TEX_FETCH mask 7, normal and reversed
first-use sequence masks 1f, integer chain f. The K442 isolated
LOD0 zero result did not recur. All centered/fractional, native,
Store and MRT regressions passed. The native view contract
passes attachment/other/base/retained; nested relative read,
absolute parent write, partial nested attachment preservation,
other mip preservation and retained lifetime have positive
hardware oracles. Keep both K441 and K443 corrections.

## Correcting the filtered oracle

The K442 authored AIR fixture uses integer GPU pixel coordinate
(as shown in the archived native NIR load_pixel_coord), adds
one half, and scales both coordinates by 1/16. Its center tap
has weight 4, its 12 other taps have weight 1, with axial
offsets of 1 or 2 and diagonal offsets of 1 texel in the
fixed 16-pixel coordinate system. The sum is divided by 16.
The near/linear inline sampler words decode to zero border
on S/T/R, normalized coordinates, linear min/mag image
filter, nearest/linear mip blending respectively, clamped
LOD range 0–65504. The independent Python model converts
each normalized coordinate to a texel-center-relative
coordinate at the selected dimension, weights only in-bounds
neighbors under zero-border addressing, blends the two mip
values for fractional LOD, and rounds sample results and
each arithmetic operation to half precision in fixture order.

For sizes 32, 16, 8 and values 0.125, 0.25, 0.5, the
predicted old constant-oracle differences are exact.

| Requested LOD | Center expected | Predicted corner | Observed corner | Predicted and observed old mismatches |
|---:|---|---|---|---:|
| 0 | 3000 | 2c80 | 2c80 | 448/1024 |
| 1 | 3400 | 3080 | 3080 | 448/1024 |
| 2 | 3800 | 3330 | 3330 | 624/1024 |
| 1.5 | 3600 | 31d8 | 31d8 | 624/1024 |

Both rebased layer cases match the corresponding last three
rows, including every reported mismatch count. The independent
first chain producer predicts the 448 old mismatches, and
sampling that nonuniform mip into the partial destination
predicts 48. These are mathematical border contributions.
The capture reports center, corner and counts, not a complete
per-lane image. K444 will check every captured pixel against
the spatial model before confirming full correctness.

## Filtered chain crash

Child 374 completed the first distinct-resource, batched,
Load/Store case, including producer, consumer and source
preserved checks. It logged the next distinct batched
DontCare-load case, then signal 11 and the failed
EXC_CORPSE_NOTIFY delivery for that PID. There is no
faulting PC, backtrace or symbolized stack in this capture.
K443 installed its signal handler only on LOD controls.
The line identifies a case entry, not an exact failing
instruction. The next iteration involves creation of new
textures/views, a new pipeline/queue and encoder/command
buffer transitions. The raw evidence cannot distinguish
a retained resource/view lifetime defect, cleanup, setup,
or DontCare load behavior; it does not prove DontCare caused
the crash. Native view-contract successes narrow but do not
eliminate these possibilities. K444 schedules all eight
permutations as independent children with signal context
and phase boundaries. The source preserves the existing
renderer behavior.

## Live chain

516 SBIconScrollView lines are retained. The later command
at 126,186,076 us is bracketed by UIKit sendEvent timestamps
125,624,717 and 126,222,735 us. This is temporal correlation
with actual touch activity; the log does not identify the
exact UIKit transaction that generated each command.

Early command 79,254,271 has BO 87 gen 1, view mips 0–3 and
source texture 3. Operations 76–78 request CPU LOD 0–2 and
write destination levels 1–3. Later command 126,186,076 has
BO 731 gen 4, view 0–5, layer 0. Operations 23–27 request
0–4 and write 1–5, alongside auxiliary BO 118 gen 4 mip 0.
Sampler slot 1 has PIPE_TEX_MIPFILTER_NEAREST (numeric 0),
linear min/mag, clamp 0–65504 and bias 0. These are logical
runtime state witnesses; the raw packed hardware descriptor
and actual consumed GPU constants are not recorded.

| Commit | BO | Mip written | Batch | Flush trigger | Group 1 sequence |
|---:|---:|---:|---:|---:|---:|
| 79254271 | 87 | 0 | 5 | 76 | 16 |
| 79254271 | 87 | 1 | 6 | 77 | 17 |
| 79254271 | 87 | 2 | 7 | 78 | 18 |
| 79254271 | 87 | 3 | 8 | 80 | 19 |
| 126186076 | 731 | 0 | 11 | 23 | 2107 |
| 126186076 | 731 | 1 | 12 | 24 | 2108 |
| 126186076 | 731 | 2 | 13 | 25 | 2109 |
| 126186076 | 731 | 3 | 14 | 26 | 2110 |
| 126186076 | 731 | 4 | 15 | 27 | 2111 |
| 126186076 | 731 | 5 | 16 | 28 | 2112 |

All ten attachment/submission joins have successful fence
completion witnesses. Source slot 3 is subsequently bound in
operation 28 and later operations. The earlier chain
consumes BO87 in operations 80/82. Shared resource and view
overlap alone do not prove same-subresource feedback; each
CPU requested LOD differs from destination mip. The trace
shows render boundaries and writeback masks and has no
calibrated live pixel quantities. It cannot identify the
earliest incorrect normal UI operation or prove selected
GPU LOD. The owner reports stale frozen normal UI and
independently verified restored stock. K444 offers an
optional separate intrusive readback variant.

# Live blur: what the K436 witnesses do and do not prove

This is offline investigation only. K437 remains byte-for-byte unchanged.
`audit-blur-trace.py --self-test [private SWEETLOG]` scans bounded marker
types and emits counts rather than addresses, pixel data, or raw logs.
Synthetic assertions passed and the full verified K436 log was checked:
14 downsample_4, 6 variable_blur_clamp_downsample, 59
variable_blur_downsample and 19 glass_background records. All 59
variable_blur_downsample records say a bound texture was the target.
That equality in staged `say_flushes` is `d->args.ftex[j] == d->target->t`
(native Lapis wrapper), not proof of overlapping mips/layers/bytes.
There are destination level records 0 through 5, with no corresponding
actual sampled LOD or view range for these blur operations.

## One command buffer example

In the K436 buffer starting at monotonic 77.151307 s, the detailed
native Gallium records connect ops 74/75 to batches 3/4, seq19/20.
Ops 76/77/78 connect to batches 5/6/7, seq21/22/23 (group 1),
writing RT0 levels **0/1/2 of one resource**, with RT1 unchanged at
level 0 and attachment/writeback masks 03. Some intermediate fence
probes return 60; the sequence later reaches success. This is not
GPU device loss or pixel validation. Op80, glass_background, triggers
batches 8 and 9. Batch 8 records level 3 of the earlier RGBA16Float
resource: the log's current op is the **flush trigger**, and cannot
by itself name the batch producer. Batch 9 records a different RT0 at
level 0. In this command the relevant texture-bind `content input`
records are absent; that marker elsewhere reports wrapper/resource
binding and same-target flags, not view bounds, mip/layer or effective
LOD. It would be wrong to label the sampled mip, assume overlapping
subresources, or call any of these the first wrong producer.

## Next fact to gather after K437

Start a single bounded witness at the first op in that repeated chain which
writes back to the wrapper it samples, and follow the first consumer to
glass/coverage and the XR output. Give each resource allocation a generation
and record sampled view base/count (mips and layers), backing identity,
plane and byte range, actual destination level/layer and rect, logical draw
op versus flush-trigger op, attachment mask and load/store, bound UBO LOD
or constexpr/filter and clamp where those are known, command/batch/submit
identity, dependency and final fence/visibility. Do not use a nominal UBO
LOD as observed shader input for variable coordinates or specialization.
Join only records with real keys and explicit dependency, not by log
proximity or identical dimensions.

Use an independent nonzero sentinel in each producer mip and a distinct
preserved RT1/coverage sentinel. Compare one same-resource **different-mip**
producer/consumer pair against distinct resources with identical
rectangles, attachment masks and submission order. Snapshot only a small
bounded set of exact subresources/regions at legal completion points.
A shader fetch from same-subresource feedback is a *separate* legal
framebuffer-fetch fixture, not a raw sampler/read-write alias test.
Reference [iDroid's in-place tests](TECHNICAL_COMPARISON.md) for ordering
and scissored preservation, not Vulkan pass barriers.

Interpretation: if both variants lose the same known marker at the
producer, fix no ordering until writeback/mask/coordinate evidence exists.
If only same-resource different-mip loses the correct marker after a
validated producer write, investigate view rebasing/alias hazards at that
edge. If coverage or earlier color changes before the fetch, look at
load/writeback first. If all intermediates match but XR differs, only
then move the witness to the isolated final blend/conversion. Keep the
intermittent BGRA8 Store check independent. No speculative fix, storage
change, or new image is part of this audit.

## Codex source follow-up

The staged K433 adapter and K432 Gallium target shipped through K437
provide distinct places to observe destination and source identity.
The CoreAnimation adapter captures the requested attachment level and
slice. K433's `pass_refusal` rejects a nonzero destination slice, and
`draw_pass` forwards accepted levels to `lapis_gpu_pass_begin3`, which
sets the Gallium surface level with one framebuffer layer. Record
the requested slice, acceptance result and effective destination.
Successful destination validation leaves the sampled level and layer open.

`tex_view` caches the default sampler view over the resource.
`bind_stage` selects inline, explicit or fallback sampler state for
declared sampler slots and fills holes for the bound texture views.
Record the source view and sampler separately at this bind. The
fallback's zero-initialized LOD clamps and mip filter NONE are coupled in
K437's default control. A later diagnostic can vary the clamp and mip
filter independently with the same integer shader and texture.

The adapter has two kinds of mip producers. Explicit render draws
carry their attachment level. `OP_MIPMAPS` calls `util_gen_mipmap` over
level 0 through the last level for layer 0, using the linear filter.
Label these producers separately. Calibrate readback with nonzero
markers before interpreting a zero at the written mip and rectangle.

`pass_first_draw` infers a load boundary from attachment wrappers and
levels. A witness can log the original encoder generation when two
encoders reuse those attachments. For a permitted DontCare store, K433
calls `lapis_gpu_discard` with a resource. The local Mesa Panfrost
`invalidate_resource` clears resolve bits for active attachments with
the matching resource. Record the per-slot resolve bits and both
attachment levels before testing whether discarding one slot affects
writeback at another level of the same resource. K436's captured masks
leave both hypotheses open.

If K437 centered controls pass, scope the first witness to the
RGBA16Float downsample and its first variable-blur consumer. Compare
same-resource different-mip and distinct-resource operations with
the same regions, attachment actions and submission order. Check
consumer color and preserved coverage before following glass into
format 552 and joining that write to the XR presenter. Use a separate
same-subresource attachment-fetch fixture. A readback can perturb
batching, so compare a trace-only execution with matching commands.
The first incorrect XR producer remains a hardware question.

### Descriptor and backing checks

The retained K437 compiler reports lower both integer controls to
`TEX_FETCH`. The AIR translator attaches integer LOD to `nir_texop_txf`
and defaults the sampler index to zero for sampler-free AIR. The
retained slot 0 and slot 1 compiler reports differ in their descriptor
encoding. For an integer case that selects the wrong level, first
record the emitted texture and sampler descriptor indices and the
effective sampler bound there. Compare the original shader across
the two clamp ranges and two mip-filter settings before attributing
the effect to the requested LOD operand. K437 compares two sampler
configurations that change both settings together.

The local Panfrost source tracks existing writers by resource pointer
in `panfrost_batch_update_access` and records access flags per BO
handle. Its writer-side reader check also consults the backing handle.
For the live traced edge, record allocation generation and both
resource and BO identity, along with the exact view and byte ranges.
Distinguish a shared resource from distinct wrappers over a shared BO
when interpreting which path resolved the dependency. The code
inspection alone does not establish a missed dependency in K436.

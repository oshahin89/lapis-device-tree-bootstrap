# K438 sampler matrix and bounded GPU startup

K438 uses the exact K437 boot as the comparison. The APFS inventory of 96
entries differs only at `/bin/lapis_content_test`. The packer reconstructs
the verified K437 payload from its original kernel, ADT, boot arguments
and ramdisks before replacing that one path. It verifies Android-tail
bytes and the full decompressed boot. The installed HakiosMetal,
Gallium, XNU, CPU fallback and modem configuration stay on their
verified baseline. Runtime modem and display behavior await hardware.

## Scheduling and expected outcomes

The automatic budget is 19 isolated children. K437 reached 20 successful
device initializations in its retained diagnostic sequence before five
pool allocation failures. Limiting new launches reduces multi-page
pool consumption. Other GPU clients also use the pool, so 19 is a
budget rather than a guaranteed capacity. The first eight children are
the sampler matrix, then the five corner cases previously blocked,
two centered anchors, native and Store controls, and the two mip tests.
The remaining K437 regression entry points are retained in the binary.

A nil GPU device exits with code 3. The supervisor marks the condition
and prints a separate skip record for every unstarted child. A pixel
failure, signal or timeout remains isolated from the following child.
Fresh processes preserve fault isolation and still consume group
allocations. The offline supervisor test exercises both ordinary
continuation and stopping on initialization failure. A separate
kernel telemetry build should measure the pool cursor and recycle
counts by allocation kind before testing a contiguous allocator fix.
Repeated initialization after pool failure has little diagnostic value
on the unchanged allocator.

| Cases | Texture slot | Sampler slot | LOD clamp and mip filter in order |
|---|---:|---:|---|
| 17–20 | 0 | 0 | [0,0] NONE, [0,0] NEAREST, [0,2] NONE, [0,2] NEAREST |
| 21–24 | 1 | 0 | [0,0] NONE, [0,0] NEAREST, [0,2] NONE, [0,2] NEAREST |

Each matrix case requests integer LOD 1. Inputs are the same known
3000/3400/3800 levels. The expected integer read is uniformly 3400.
A result of 3000 identifies the mip-0 marker. A clamp-only dependence
would group results by clamp across both filters. A mip-filter-only
dependence would group results by filter across both clamps. Both
factors may interact, or results may differ by texture slot. The
LOD and pixel tuples make each interpretation independently checkable.

## AIR, native code, and descriptor evidence

K437's slot-1 control had no declared sampler. The Gallium binding loop
fills undeclared sampler slots with the fallback, so setting an explicit
sampler only on that texture slot would fail to exercise the matrix.
The delivered revision derives the new slot-1 function from the slot-0
fixture by changing only its name and texture binding. Both matrix
functions declare unused sampler slot 0 and both explicitly bind 0.
Their AIR read remains `air.read_texture_2d.v4f32` with integer coordinates
and the same 32-bit runtime LOD. The AIR operation has no sampler
argument. The declared slot allows Gallium to supply the descriptor.

Offline compilation confirms NIR `txf` and Valhall `TEX_FETCH` for
both. The slot-0 packed handle in the retained disassembly is
`(0x20001800, 0)`. The slot-1 instruction uses `wide_indices` and
shows `(0x3000000, 0x4000002)`, with the sampler handle for slot 0
and the texture handle for slot 1. The source constructs a default
texture view across the three levels 0–2 and the single 2D layer.
The current image logs the requested descriptor configuration,
oracle and pixels. Effective runtime descriptor words, sampled layer
and hardware LOD selection require a separate bind/descriptor trace.
For the synthetic test, the known pixel marker provides an independent
level discriminator. K434's different immediate encoding experiment
did not fix the dynamic fetch and is not part of K438.

## Separate live QuartzCore measurement

Keep K438 as the standalone sampling and schedule experiment. The
next live diagnostic should preserve the baseline renderer and target
one RGBA16Float source-to-variable-blur edge and its first glass
consumer. First record a bounded trace during one known touch and
present window. Use encoder generation at the Metal adapter, and
resource/BO generation, plane, stride and byte interval at descriptor
emission. Join the actual draw ID and batch ID to per-attachment
level, layer, extents and resolve mask, then to submits and fences.
Log the shader form, sampler descriptor, view range, and actual
LOD only where supported. Store requested bindings alongside
effective bindings. A batch flush trigger is not the draw's ID.

Then use an independently calibrated pixel variant on the same
edge. Compare legal same-allocation different-mip sampling and
distinct-allocation sampling with identical regions, initialized
nonzero markers per mip, and a distinct preserved coverage marker.
Run the trace-only control separately to measure any batch or order
changes from readback. A nonzero source marker at the exact
producer level followed by the mip-0 marker would implicate source
selection. A correct producer with the same marker lost only
on aliases would prioritize dependency or descriptor rebasing.
An already-wrong producer or lost coverage plus different resolve
bits would prioritize load/writeback. If blur and coverage are
correct, follow the glass output to XR before revisiting downstream
conversion. Same-subresource attachment fetch needs its own legal
fixture. This live measurement is a follow-up, pending synchronized
per-pixel evidence, and is not baked into the sampler matrix image.

## Build and mobile use

From the checkout root, pass a new artifact directory to the build.
The staged K437 AIR files stay byte-identical. The offline compiler
check includes the added slot-1 fixture, and the signed HakiosMetal
rebuilt during validation matches the installed K437 binary.

```sh
out=$(mktemp -d artifacts/.gpu-k438-sampler-matrix.XXXXXX)
bash device/experiments/ui-k438-gpu-controls/build.sh "$out"
```

Use the [mobile lab kit](../mobile-lab/README.md) and the K438 image
digest in the delivery manifest. Verify recovery access from a
separate fastboot host before flashing. Keep the interactive flash
and restore confirmations in separate commands. Collect SWEETLOG
using label K438, then restore and independently hash the entire
stock boot partition. Report the visible result and the approximate
time of one deliberate gesture after Lock Screen settles. The
stock hash is
`93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`.
Summarize the private capture with
`python3 -B device/experiments/ui-k437-isolated-lods/summarize-k437.py --k438 PRIVATE_SWEETLOG`.

### Verified delivery manifest

| File | Bytes | SHA-256 |
|---|---:|---|
| k438-sampler-matrix-v2a.img | 67108864 | a9525e5f1386fa8d0c98f0dc82aa29d57f8e558e73353f6d87c49d77ebba6ea1 |
| k438-sampler-matrix-v2a.img.gz | 26924518 | 3897e066bec4d9bc8468c6977c101ef27b178dd85779f01935198c905f9f6c48 |
| k438-v2-part-01.zip | 6731304 | 12e2253e498748630cb0ffc7c40612cd4a0ea29b2089633c6ff211c629acbfc6 |
| k438-v2-part-02.zip | 6731304 | 3e7f61f19ec801080b53a2f2b5d4fc64730a76d20e1f23a7f7b878c2fe870d9d |
| k438-v2-part-03.zip | 6731304 | cc6f740fdfd5a6a5549792990251484e3259d0b94bc784eb8acf2609eec0486c |
| k438-v2-part-04.zip | 6731302 | 08165008882c2893b5614c468f59296168080e971e06110cd76f63f329c17530 |

The four ZIPs store contiguous pieces of the gzip in numeric order.
ZIP integrity tests passed. Concatenating extracted members matches
the gzip byte-for-byte. Decompressing the gzip matches the image
byte-for-byte. The v2 name identifies the corrected sampler fixture.
Deliver through private Codex Remote workspace files.

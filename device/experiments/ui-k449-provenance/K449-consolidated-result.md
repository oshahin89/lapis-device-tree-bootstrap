# K449 consolidated hardware result and root-cause investigation

## Capture integrity and scope

All three original private files were independently read and decoded using
the K439 fixed-record header parser, chronological ring decoder and K446
blob parser. Every file is 4,198,400 bytes, SWEETLOG v1, ring capacity
4,194,304 bytes, K439REC1 present, valid padded fixed records. The exact
original hashes and limits are below.

| Capture | SHA-256 | Cumulative bytes | Flushes | Overwritten | Valid blobs |
|---|---|---:|---:|---:|---:|
| Late | `7040633a83898768f2724b949814a28d3dbbb8dbfb9da7a38349225887e33c1a` | 4655538 | 405 | 461234 | 81/81 |
| Active | `9ebddc0ba2b2c956d32cfd390478ebe89ae5e90265003470664c448ded9925c6` | 5158470 | 403 | 964166 | 83/83 |
| Allocator | `d26e3287658ee9860a48638f398abf97d57fc4755850a530c175077eddb53041` | 3489376 | 420 | 0 | 50/50 |

Owner observations: Late showed a normally illuminated Lock Screen initially,
then sudden dimming, swipe-triggered flicker and increased brightness, with
the same visible frame. Active was black after the Apple logo. Allocator
showed an extremely dim Lock Screen without visible touch-driven updates.
The device is back in Android on Allocator. The owner verified both direct
Late→Active and Active→Allocator writes and independent complete readbacks;
expected current boot_a is
`851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934`.
No computer-side device operation performed. Stock backup and verified
fastboot recovery remain required.

## Allocator and spatial failure

All 19 isolated processes completed; 15 oracle passes and four exit code 1
(status 256). No spawn, timeout, signal, initialization or setup failure.
Actual run order is 16,17,18,1,6,5,14,0,8,13,15,19,20,21,22,2,9,4,7.
Masks are indexed by **run ordinal**, not case number. Done/wait=7ffff,
pass=47ffe, other supervisor masks zero. Original K448 cases 1 and 6 now
pass; cases 16–18 all initialized and executed. 17,18,19,20,21,22 pass.

Independent `audit-k449.py` recomputes the FP16 sum (rounded after each
addition in NIR order x+y+w+z), exponent-based sanitizer, raw sample and
constant control, accepts alternate NaN payloads only for expected NaN,
and compares every actual half word with its own oracle. It also checks
each individual mismatch/seed/old/nonfinite mask bit against the compressed
pixel data. All 38 compressed maps validate byte lengths, offsets, zlib
termination and both FNV tags. All 2,801,664 lanes classified independently,
including all 19 retained result slots. Each case has 36,864 pixels and
147,456 lanes; every failed pixel differs in all four lanes and is exactly
RGBA=(3000,3000,3000,3000). Every other pixel matches the defined oracle.

| Case | Input / state | Bad lanes | Changed px | Seed px | Old px | Nonfinite lanes | Correct px |
|---|---|---:|---:|---:|---:|---:|---:|
| 16 | mixed, original Isrc, RT0 Clear | 64128 | 36864 | 0 | 16032 | 0 | 20832 |
| 2 | uniform +Inf RGB finite alpha, original Isrc, Load | 147456 | 0 | 36864 | 36864 | 0 | 0 |
| 9 | mixed raw sampler, Load | 87680 | 14944 | 21920 | 21920 | 11520 | 14944 |
| 4 | uniform finite half sum overflow, original Isrc, Load | 79296 | 17040 | 19824 | 19824 | 0 | 17040 |

The other 15 cases have zero mismatches, changed=36864, seed=old=0.
The counter definitions in the deployed `lapis_content_test.m:inspect`:
bad counts lanes failing the oracle, changed counts pixels differing from
the chosen four-channel sentinel, seed counts exact sentinel pixels,
old counts exact pre-pass uploaded 0x3000 pixels independent of sentinel,
nf counts actual exponent-31 lanes, not pixels or nonfinite inputs.
For case 16 the Clear sentinel is (3600)^4, pre-pass upload (3000)^4.
No pixel equals the clear sentinel, 16032 equal the older upload,
19664 equal sanitized (0,0,0,3c00), and 1168 equal finite
(3400,3800,3a00,3c00). Changed therefore includes old upload pixels.
This is stronger than merely missing a fragment after a successful Clear:
the expected clear value is also absent at those locations. The capture
does not distinguish physical tile memory, final backing bytes and CPU
read visibility. Case 9 includes 6144 +Inf lanes and 5376 canonicalized
NaN alpha lanes, and 3424 valid overflow-input pixels, so the raw shader
can propagate exceptions correctly where it writes. Case 2 never changes
any of the old values despite accepted submission. Cases 2,4 do not
demonstrate incorrect arithmetic in pixels actually changed.

### Spatial masks and actual selected code

The audit prints exact row-run boundaries (row start, interior/exterior x
edges) from every validated private map. Case 2 is all 192×192.
Case 9 has baseline x>=128 OR y>=128, plus x64..127 on rows64–84 and
x64..95 on rows104–106. Case 4 has the same baseline with correct
subregions within x128..159 on some rows69–95. Case 16 contains multiple
different bands and holes: rows0–22 x64..191, rows23–63 x128..191,
rows64–86 x64..191, then irregular row runs; rows121–127 and176–191 all
correct. All x transitions align to eight logical pixels (64 bytes for
linear RGBA16Float). Some y transitions are odd rows. Mixed 32×32
analytical squares: case16=12, case9=3, case4=1. Mixed 16×16: 23,6,3.
The data are inconsistent with a mechanism that only omits complete
32×32 or 16×16 squares; line/burst visibility and selective writeback
are candidates, but measured address-level hardware mapping is required.

Source-level native tile estimate: Mali-G615 model budget=32768 bytes,
optimistic pipelined color budget=16384; `pan_cbuf_bytes_per_pixel`
includes both RGBA16F views (8 bytes per pixel each), one sample, no
depth, `pan_select_tile_size` yields 1024 pixels (32×32) on arch11.
The actual FBD tile size, addresses, stride and writeback words were
not captured per fixture. `pan_csf.c` arch11 fragment setup explicitly
sets TEM_POINTER/TEM_ROW_STRIDE zero and runs fragment without tile
enable map. Inspect the real FBD and CSF packet on K450 rather than
assuming an enabled rectangular tile mask.

Exact decoded native address joins: original cases 0,1,2,4,6,16,17,18
VS ffff8580 (512 bytes SHA
`1461a53447fcd1ef0ee1ee58ef97e27617320fbc87be6a59ff3b50aa6ab35d8c`),
FS ffff8400 (384 bytes SHA
`d8a00962efbb03959cd220337b1e60c97dad412388b4437358cc8cab7fe1438f`).
Case9 raw uses ffff8500 with the same VS bytes and ffff8400 raw 256-byte
FS `cd064445666fcb0e9f5af439f835ba2dd7204d1d039d4b962ba84ee177aec915`.
These match the corresponding original/raw K447 code; K448 cases0/1/6
selected the same original bytes. Retained state is full 192×192 scissor,
no cull/discard, RT0 independent blend disabled mask f, RT1 mask0,
native clear8 except case16 clear c, resolve c, draws4. The final three
fields are Gallium attachment bitmasks (not numbers of draws); the
original full-screen fixture uses 24 indices. Original NIR uses
FP16 txb texture3 sampler0, half additions, bitwise exponent test, bcsel,
RT0 xyzw store; validated disassembly from K447/K448 contains native
FP16 sample/add/select and blend invocation. Case9 raw lacks sanitizer
and still has seed retention. The arithmetic branch alone cannot
explain the full set. K448's case1 failure crossed the finite stripe
and case6 failure was bottom-right 4096 pixels; K449 same source/code
cases1/6 pass with differing schedule and allocator. Neither schedule
nor new allocation policy is isolated by that comparison.

### Pool/lifecycle and completion audit

Final retained pool reuse=1181 largest=505 free=33 high=519; groups
create22 destroy21 retired0 tail505 recycled33, slot28 empty.
`pool.h` tracks free pages, merges contiguous recycled ranges with virgin
tail, prefers best-fit, zeroes reused allocations; largest includes
unallocated tail, reuse is cumulative recycled page events rather than
unique pages. 1024-page control pool, 519-page high-water, 33 returned
below high-water. 19 repeated fixture group/VM2 initializations reuse
the same numeric group slot and tiler heap VA, while BackBoard group1
continues. A remaining created group including the live group is
expected. No retained group allocation failure or retirement.
The earlier K448 -4 was the multipage allocator ignoring recycled
pages; the corrected candidate resolves that observed exhaustion
under this workload. General GPU BO lifetime and firmware mapping
correctness remain unproven; visual freeze persists.

Source audit of the exact staged Allocator `lapis_gpu.c` confirms two
completion visibility gaps to instrument: `lg_cleaned_seq[8]` is keyed
by recycled numeric group slot, and group creation/teardown does not
reset it. `lg_done_seen` treats a greater prior cleaned value than
current done as a reset, but at equal old/new done/seq it skips the
clean for a new incarnation. `lg_l2_clean_locked` returns void after
polling for up to 20ms, and the caller still updates cleaned sequence
and returns success when the clean interrupt is unconfirmed. This
is a source-level possibility, not proof it occurred in these four
failures. Only first five cleans are logged; capture cannot reconstruct
all such decisions. `lapis_gpu_group_wait` checks completed sync
before fatal status. Existing submit wrapper executes GPU cache flush,
WAIT and sequence store; userspace DRM performs CPU cache maintenance,
so simply adding a broad flush would confound the result. The
userspace `known_done[64]` and map generations, pan_resource wait,
preload/resolve, job-submit result handling, valid bits and reuse
must be recorded at the exact draw/BO. The 5×2MiB tiler heap chunks
and recurring heap GPU VA require separate allocation-generation
and error-status recording. A recorded BackBoard CSG1 fault is
not proof of fixture group2 failure.

## Live frozen interval

Late 723 PLAN/EXEC pairs, Active 739 pairs, all unique exact command/op
keys, across five selected commands per image. Active commands cover
154,132,120,197,136 ops. The passive and active images have the same
kernel; active readbacks can flush/resolve/wait at different points.
All 20 retained per-phase samples join identical writer/sample/newest
generation and exact writer/sample command stamp. This fixes the old
bounded-ledger age mismatch, but tracks accepted operations and sampled
content rather than actual fragment coverage. 638/929/471
SBIconScrollView occurrences (Late/Active/Allocator), including
ongoing input/gesture updates; no system-wide freeze inferred.

| Image | SID | Generations of retained phase samples | XR tag | Converted / mapped | Exact wait/swap/mapped samples |
|---|---:|---|---|---|---:|
| Late | 1 | 14,149,514,817,1206 | f2f9601c | 2a8f28a2 / 412fee29 | 23 |
| Late | 4 | 17,128,390,841,1149 | 8805b8d6 | 7923f5cb / 7c02c300 | 27 |
| Active | 1 | 43,60,334,681,855 | 50fa0226 | 23c1cb91 / 23c1cb91 | 21 |
| Active | 4 | 34,85,323,685,829 | 18516a55 | 636bd1c3 / 636bd1c3 | 26 |
| Allocator | 1 | no late generation ledger | f3221845 | 845c3305 / 845c3305 | 18 |
| Allocator | 4 | no late generation ledger | 78285e17 | 68e26f57 / 6bbdfe41 | 19 |

Each also has ten other early exact triples. Every matched triple has
graphics=1, late=0, successful wait and monotonic sequence timestamps.
Converted vs mapped fingerprints may differ due to the existing
sample domains/conversion; neither is a complete byte comparison or
physical scanout address. Late SID1 sparse grid nonzero min742 max65535,
SID4 min140 max785 with 86/144 <=512. Active SID1 min69 max393
(all <=512), SID4 min0 max442 (142/144 RGB zero). Allocator SID1
all 144 RGB zero opaque, SID4 min419 max2310. These sparse values
support an upstream stale-content investigation despite real writer
generation progress. They cannot identify the exact depicted UI or
prove a display-controller fault.

### Exact Active command 165249276

Selected after a touch stamp 165245672 (~165.249s command); 197 accepted
operations. Four authenticated indexed vertex/index/UBO sets decoded
with the original VfxU10Xh NIR matrix, UV scale/offset and scissor.
All indexed data is in captured ranges. CPU reconstructs axis-aligned
two-triangle quads at pixel centers with clip w=1/z=0, no cull/discard.
All four use the same 512-byte VS SHA as above; ops28/38/39 use the
same exact 384-byte original FS, native fff1c700/fff1c900. Op40
uses fff68000/fff6cd00, Ccl FS SHA
`da534bebbe72ad6df228272dafc0b7b64b792124657448d84589f6b62ddb40e1`.
The captured AIR and NIR are validated; Isrc samples FP16 with
texture3/sampler0, bias -16, no discard, sanitizes only nonfinite
sum/alpha. Ccl additionally clamps UV to its UBO rect before sampling;
op40 bias0, clamp=(0.0078125,0.002604167,0.3203125,0.997395873).
Both write xyzw, RT0 mask f blend disabled, RT1 mask0.
Source UNORM16 is finite and bounded; sanitizer cannot mathematically
zero finite normal nonzero alpha/RGB values that the GPU actually samples.

| Op | Actual geometry and coverage | Subresource / attachment | Pixel evidence |
|---|---|---|---|
| 28 | 6 indices 0..3, viewport1280×2752, scissor1261×2707, quad x1..1243 y1..2689; 3,338,496 covered, 6,210 of 8,827 measured output locations covered | SID1 BO63 g0 fmt552/native60 pitch9984 → RT0 id1957 BO550 g3 RGBA16F pitch10240 mip0/layer0, Load/Store, RT1 DontCare | source 8,694 nonzero RGB and alpha, min75 max441; RT0 before/after all sampled RGBA zero, same tag042d77a5 |
| 38 | 48 indices 0..31, viewport/scissor64×192, right-clamp quad covers 43×192=8256 | same SID1 → id2100 BO598 g3 pitch512, RT0 Clear/Store | source same nonzero tag3d9ca120, output omitted |
| 39 | 12 indices 0..7, 22×192=4224 covered | same source → same BO598 g3, Load/Store | source same nonzero, output omitted |
| 40 | 6 indices 0..3, viewport/scissor128×320, full 40960 pixels, UV clamps to source rect | BO598 g3 format115/native56 → BO44 g6 id1972, mip0/layer0/plane0, pitch1024, six mips, RT0 Clear/Store, RT1 BO973 g9 | all 40960 output pixels RGBA zero, including alpha, no error |

Op28 source sampler0 min/mag nearest; ops38–40 linear; mip NONE,
normalized, texture view mip0 layer0. Source op28 UV is effectively
1:1 with one-pixel destination offset. Source sampled rows
0,447,895,1343,1791,2239,2687 differ from the five covered measured
destination rows mapped back by y−1. We have established substantial
intentional coverage, but no exact matching source texels at these
sampled destinations. All seven rows of the source are nonzero and the
output is zero even within the drawn area. Strong evidence for a failed
producer or visibility path, not a full paired per-pixel oracle.
Another possibility is actual GPU texture content differing from CPU
readback. Need pair actual consumed input and output coordinates.

Operations38/39 together geometrically cover 64×192; the readback
predicate rejects widths below128 and the per-phase input/output
budget is four each. Therefore the actual input to op40 is unobserved.
Op28 is a distinct RT and cannot be conflated with this branch.
Op38 submits 6060→6061, op39 accepts a draw without increasing submit
count (6061→6061), op40 6061→6062; operation triggering submit cannot
identify all batch members. Ops41/42 captured source and target BO44
g6 different mips, followed by further variable-blur draws through
mip5 and glass ops46–48 writing SID1. Detailed slot identities beyond
op42 omitted, so exact BO44-to-glass sampled view and fully joined
glass/present dependency remain unresolved. The K449 Active readback
mode changes scheduling and can change visible output. A source filter
on live sampled coordinates and an output probe before/after exact
writer is required; selected command belongs to a much later scene
than initial black display. No live nonfinite evidence that ties
case2/4 to the black screen.

## Brightness ownership

The original K448 source review still applies: injected BackBoard
BrightnessSystem/Client→sysctl hw.backlight.level and auto, kernel
ambient lux + automatic offset/hysteresis/ramp and gamma map
`bl_level_to_raw`, then DSI video command 0x51 two-byte DBV with
VM_CMD_DONE acknowledgement. Late and Active instrument this policy
without replacing it; Allocator has the old 12-send cap.

| Image | Retained policy samples / time (s) | auto/user/power/cap | Ambient mLux / offset | policy goal / ramp level | mapped/raw | Actual logged DCS |
|---|---|---|---|---|---|---|
| Late | 149 / 99.751–109.712 | 1/1000/1/1000 | 41281–65798 / 624 | 963–998 / 966–999 | 3800–4084 | 156, 3800–4084 |
| Active | 160 / 118.473–158.023 | 1/1000/1/1000 | 12702–66189 / 625 | 864–992 / 964–998 | 3783–4076 | 167, 3407–4095 |
| Allocator | no policy instrumentation | unknown during retained cap | unknown | unknown | unknown | 12, 1075–3399 |

Allocator first DCS sequence 1346,1284,1221,1169,1121,1075,1633,2133,
2555,2901,3175,3399; all taken. Late/Active first/last commands near
upper range with fluctuations. Retained Late window does not cover
the entire owner-observed abrupt reduction; Active is physically black
with high accepted DBV at later times, no photometric measurement.
Policy trajectory is consistent with automatic control; no evidence of
thermal cap or power-off in instrumented interval, or competing level
owner. Earlier boot messages may be overwritten; no exact flicker
timestamp or physical scanout data. Content luminance and actual DBV
both can vary; no attribution of specific flicker to either yet.
No brightness policy change justified.

## Revisions and references

Source recipe commits: K447
`95c5c76714b440d7ccab5f7170a3351033f01c72`, K448
`adf8938144fb0c2965739f1614846d6cca7aa923`, K449
`a5add0cb58330c82f00eb6730a6d8c883f83b51b`;
mobile test-to-test `ea02866a1c1e0b337122cba09d5a5360fd409ac4`.
See [build recipe](README.md), [manifest](ARTIFACTS.md),
[K448 results](K448-result.md) and [visual history](../ui-k448-nonfinite/VISUAL-REGRESSION.md).
Exact archived K448-nonfinite and K449-allocator signed Gallium SHA
`1558fe7d56060395272c4c31f5ee0da83c213c33421186abae079821936317e4`;
Mesa 26.3.1 upstream archive SHA
`4e4e438eac7b840a9383988cbb7c08dad8041da544b9319fc26d319fa7348961`.
Use archived staged sources and recorded relinks; unrelated dirty
checkout modifications are not deployed source. K441 table7, K443
views and K444 spatial fixes remain baseline. Exact K429 image failed
again in K448, so chronology alone does not isolate a post-K429 regression.

Pinned [iDroid comparison](../../research/idroid/TECHNICAL_COMPARISON.md):
metal2vulkan 13d88d6e636b3b8052906604d8ec29a11eb212ec view/backing tracking,
iDroid 2ab86195aef763ba3857a4fb9de28423821d7c7b in-place attachment
reads, f3c5dd0c3fb0eed37f34fb63c235c0f555302ab0 dirty shadow subresource
tracking. Their useful semantic controls are distinct resource vs same
subresource and preserved pixels across load/store; no Vulkan barrier
or driver-specific workaround transfers directly. Pinned upstream
[UEFI/kernel comparison](../ui-k448-nonfinite/UPSTREAM-UEFI.md):
v0.8.0 peeled 34f62f9b00028eab92c50f7224890354f31160e0, kernel
4c336d7265cf0d313dd166bf919f06334a38f964; Adreno recent
e0a081abc507a8856b09576efbfb901dfc7497de tracks owner/reuse,
2d101f8c6bcd4b9871ed94508b1642f27fb90720 traces CAMetalLayer
drawable stalls outside window server. Relevant concepts are lifetime
and exact drawable identity; neither demonstrates a Mali writeback fix.
No new upstream imports or boot migration.

## Conclusion

Confirmed independent fixture failure is intermittent retention of old
RGBA16Float data across both sanitizer and raw shaders, including a
distinct Clear sentinel. The live compositor generates new accepted
commands and writer generations while late sampled XR content does
not progress. Exact op28 coverage and op38–40 geometry are now known;
the upstream sampled-to-written pixel relationship is still incomplete.
Current leading diagnostic branches and the minimal controlled sequence
are in [K450 plan](K450-plan.md). No new production fix or hardware
image is prepared.

## Offline validation performed

- `audit-k449.py` on all three supplied originals passed all exact
  file/header, fixed record, ring, blob, operation, status, independent
  pixel/mask and geometric checks. Original unmodified images remain
  as recorded in the artifact manifest.
- Host `test-pool.c`, `test-selector.c`, `test-brightness.c` passed
  with -Wall -Wextra -Werror, C11, using the archived backlight header.
  The first standalone brightness compile lacked that private include
  directory; adding the archived path resolved it.
- `test-completion-model.py` passed the existing decision model.
- All 19 mobile host workflow scenarios passed, including bad known
  source, unknown source, write/readback rollback and verified receipt.
- No K450 kernel/compiler/renderer or images built at this gate.

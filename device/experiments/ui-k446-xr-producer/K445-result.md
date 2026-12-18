# K445 hardware result and upstream XR producer

The owner reports good brightness with persistent flicker and frozen Lock Screen for Producer, and a completely black display for Readback. Stock boot was independently restored after both. The timing of the transition to black relative to the active readback window is unknown.

## Capture integrity

Both captures are 4,198,400 bytes, SWEETLOG v1, 4,194,304-byte ring, K439REC1 valid. Both retained all console payload without overwrite.

| Capture | SHA-256 | Payload | Flushes | SBIconScrollView occurrences |
|---|---|---:|---:|---:|
| Producer | `b7b744c3f4210fc9c7ddee80e0aa0138fa6ab18ca4a0c0502707a7fa07a9d5da` | 3577685 | 411 | 577 |
| Readback | `56684540062d82a2f41f5db8c3d97a24fae4f6555f4aa3e4a9ff0894ee10f263` | 3575495 | 423 | 396 |

Both have group create/destroy 2/2, retired 0, tail 776, recycled 35, and no retained allocation failure. No generic synthetic tests were scheduled in K445. The auditor checks the raw sizes, hashes, fixed records, exact operation identities, pixel statistics and selected presentation handoff.

## The shared producer topology

Both selected commands use the following actual shader names and resource chain. They are different scenes with differing geometry and clear actions.

| Operation | Shader | Producer c129052111 | Readback c125074939 |
|---|---|---|---|
| 2 | VfxXh + A3Xhfcx | Prior SID1 XR writer | Prior SID1 XR writer |
| 3 | VfxU10Xh + TimgA3Xhfcx_Isrc | Prior SID1 XR writer | Prior SID1 XR writer |
| 4,5 | VfxU10Xh (37 NIR instructions) + TimgA2Xhfcu_Isrc (21) | SID1 BO63 g0 → BO684 g3, 640x960 | SID1 BO63 g0 → BO331 g5, 640x320 |
| 6 | VfxU10Xh + TimgA2Xhfcu_IsrcCcl (26) | BO684 → BO750 g1, 768x1088 | BO331 → BO209 g7, 768x384 |
| 7–11 | Variable blur adjacent mip chain | BO750 levels 1–5 | BO209 levels 1–5 |

SID1 is Metal552, native Gallium60, 1242x2688, 9984-byte row stride, mip0/layer0, fragment texture slot3. Both intermediate RT0 textures are Metal115 (native56, RGBA16Float), pitch5120. RT1 is a separate RGBA16Float attachment (passive BO687 g1, active BO332 g1). Op4 active clears RT0 to zero and RT1 has DontCare load/store. Op5 active uses Load for RT0 and RT1 DontCare store. Both active draws have 48 vertices, one instance, full 640x320 viewport/scissor. Passive op4 uses Load and 48 vertices; op5 has 54 vertices and full 640x960 viewport/scissor. Native sampler descriptors, actual shader AIR, full vertex and uniform ranges, output write mask and coverage were not in the K445 record for these single-mip nonalias draws.

At active operations 4 and 5 all 8694 sampled XR pixels have nonzero RGB and alpha, with matching source fingerprint c5b7706f. The raw representative RGB words range 151–785 (about 0.0023–0.012 for UNORM16), including different spatial samples, alpha ffff. Both following full RT0 readbacks are zero in all 204800 pixels, four lanes including alpha, no read errors, tag 1b309dc5. Op6 samples the full zero intermediate and its 5376 output samples are zero; all five subsequent mip output images are fully zero (73728, 18432, 4608, 1152, 288 pixels). These data identify the earliest observed zero transition. Correctness still depends on the actual producer shader, transformation, intended coverage and blend state.

The K445 active readbacks alter native submission boundaries. Op4 readback forces batch3 group1 seq1594 (attached/writeback 03/03) and op5 forces batch4 seq1595 (03/01); both submit and fence result 0. Passive ops4/5 share batch2, flushed by op6, seq1903, writeback03. Intermediate fence result60 records precede final result0 at op7. The active op4 output valid bit is 0 immediately after draw before the CPU transfer, then the op5 pre-state reports valid1. This is a pending-batch/transfer observation, not proof of premature invalidation. The selected commands are bracketed by UIKit events (passive 128196796 →129101642; active 124994084 →125488084 microseconds). The records establish UI activity; they do not associate individual UIKit layer updates with exact pixels.

## Glass and presentation

Active op14 is variable_blur_vert_lph + glass_background_cr_lph, scissor (497,2185,248,126). All 31248 pixels read before and after have nonzero color and alpha and the same sampled fingerprint 03e4e645. Active op18 has scissor (29,2335,1184,346), 8288 sampled pixels before/after, tag 415dcce9, all sampled nonzero. Representative RGB ranges are 154–202 and 133–576 respectively. The full op14 scissor has equal fingerprints and representative samples; this does not establish bitwise identity or expected output. Op18 samples only seven rows. A transparent blur input, clipping/geometry, shader math or blend state may yield a no-change draw. A calibrated expected result is unavailable until the actual shader and input geometry are known. Passive uses a different glass shader, glass_background_sdf_cr_lph (2978 NIR instructions).

The active command finishes 125250260 with fence result0, 120 ops, 15 submissions. SID1 handoff is directly recorded at 125250302–125250328, pitch9984, status0, seed1/1, XR tag befa6f13. An exact swapwait→swap→mapped-framebuffer record join at swap366 (126913113) has SID1, XR befa6f13, converted fb9a7e66, mapped framebuffer d228a536, graphics1 late0; earlier swap348 already has the same tuple at 124631899. The stable tag cannot uniquely associate swap366 with this command. Across the active capture there are 42 exact presentation joins (16 of this tuple); across passive, 52 (26 of SID1 tag c996b39e, RGB ae8e4120, mapped74076058). Both runs show converted/mapped fingerprints that can differ in the normal pipeline. These are sampled fingerprints and mapped memory witnesses. No physical scanout address or full pixel equality is established. Near-black nonzero raw source words also do not imply a visible lit screen. The black active display could have preceded the selected readback; changes in batch count, scene and synchronization prevent attributing the physical difference to a single cause. No brightness or display-controller change is justified.

## Local shader availability

The existing iOS27 QuartzCore default.metallib and the two archived K434 subcontainers were inspected locally. The 8,682,464-byte file contains the original two subcontainers. The first contains AIR wrappers for named functions, but neither exact producer entry. The second contains VfxU10Xh and IsrcCcl name/compiled-pipeline metadata without the LLVM-wrapper magic; the exact nul-terminated TimgA2Xhfcu_Isrc name is absent. The local default.pipelinelib directory is empty. The previous shader trace reported only entry names and instruction counts. It is therefore impossible to statically reconstruct the exact runtime-specialized AIR or native binary for the selected draw from K445 alone. Using the generic QuartzCore vertex function or the related IsrcCcl entry as the original Isrc would produce an unsupported oracle.

Source inspection of the exact K445 renderer maps Metal552/553 to PIPE_FORMAT_R16G16B16A16_UNORM, Metal115 to PIPE_FORMAT_R16G16B16A16_FLOAT. The legacy XR encode hook returns false. The view template uses the backing resource format and native default swizzle, then bind_stage uses the inline sampler where present, the explicitly supplied sampler otherwise, then the default. Independent blend masks are intersected with actual fragment color_writes. The missing runtime witnesses are the exact stage's shader-derived output locations, sampler/view hardware state and swizzle, geometry/UBOs, blend state and GPU-visibility evidence. K446 supplies these where bounded and adds an offscreen known-input comparator. No production change is inferred from the zero source.

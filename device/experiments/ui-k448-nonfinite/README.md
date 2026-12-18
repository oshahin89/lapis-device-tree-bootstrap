# K448 nonfinite failure isolation and early XR provenance

[K447 hardware audit](K447-result.md) establishes all eleven finite/raw cases pass and case9 selectively retains the entire Load seed at 18456 pixels, with all changed pixels matching the intended sanitizer. The native case9 FS matches the finite fullscreen and selected live Isrc program byte-for-byte. Early SID1 content is consistent with opaque black and SID3 with dim content before the exceptional fixture; the two problems have no demonstrated causal link. Both K448 images are diagnostic, preserving all validated renderer decisions.

## Primary image: nonfinite fixture and passive early trace

The original runtime AIR/vertex data are generated from the exact private K446 capture and verified as in K447, with matching K447 native fragment binary. Original shader and original calibrated fullscreen geometry, source dimensions 1242x2688 RGBA16Float, nearest normalized sampler0, bias -16, MRT RGBA16Float, Load seed0x3000 and indexed draw are the reference from K447 case9. The 19 bounded isolated children start after 80 seconds of their boot job to reduce interference with the earliest presentation window. Each has a 15-second timeout; if multiple timeouts occur, the aggregate done mask will show any children still pending at capture. The previous 11 generic/finite passes are not repeated as a sweep.

| Case | Controlled input or change |
|---|---|
| 0,1 | Original exceptional spatial draw, independent repeats |
| 2 | Uniform positive Inf RGB with finite alpha |
| 3 | Uniform NaN alpha |
| 4 | Uniform finite half operands causing sum overflow |
| 5 | Uniform ordinary finite control |
| 6 | Uniform negative Inf RGB with finite alpha |
| 7 | Uniform positive Inf alpha |
| 8 | Same spatial draw, rotate input bands by one |
| 9 | Spatial raw FP16 sample, no sanitizer |
| 10 | Exponent-field numeric output (sum, alpha, red, green) |
| 11 | FP16 R+G+A+B sum output with known finite companion channels |
| 12 | Exponent-31 predicate as separate 0/1 output lanes |
| 13 | Equivalent AIR conditional-return sanitizer; optimized code uses a distinct comparison/MUX arrangement |
| 14 | Constant sanitized 0/0/0/1 output through the same indexed geometry |
| 15 | Original spatial, single RT only |
| 16 | Original spatial, distinct Clear seed0x3600 over prior Load seed0x3000 |
| 17 | Original spatial, strict unflagged half additions |
| 18 | Original spatial, four separate indexed draws in one encoder |

Each uniform case uses the same full-viewport four-stripe geometry and source dimensions with one input value across the texture. Spatial cases check the original four bands with known independent half words. The strict derivative removes AIR fast flags only; the existing translator's nir_fp_exact does not set every Inf/NaN-preservation control and the offline machine body is identical to the original. The AIR conditional-return derivative optimizes into selection, with different polarity/register allocation; it is a lowering comparison, not an independently verified hardware branch. No production compiler behavior changes. The independent Python oracle models half rounding/overflow, classification, exponent outputs and sanitizer. Raw cases compare NaN class rather than payload. The constant output control may choose a different linked VS variant, captured separately.

For each completed draw, all 147456 lanes are checked, every stripe records actual representative RGBA and expected words, seed counts, changes and mismatch counts. Every 16x16 analysis block reports bad-pixel/seed counts. A full lossless zlib-compressed mask encodes four mismatch bits, chosen-seed retention, old-seed retention and any nonfinite channel for each pixel. Full exact output pixel bytes are compressed and recorded if <=32768 compressed bytes; an unexpectedly noisy image exceeding the bounded budget emits an explicit omission, while the complete mask survives. Each compressed map has byte offsets, length and FNV for both raw and compressed data. Use `read-maps.py` privately to validate/decompress. Retained slots8–26 store per-case stats, 29 status masks, 30 done/pass and 31 identity. Existing allocator slots27/28 remain intact.

A uniform exceptional failure across the full destination supports data-dependent arithmetic, predicate or write gating; if uniform cases pass and the rotating spatial case fails, inspect boundaries, varying/control execution and mixed-tile behavior. If changed pixels are correct but seed retention follows fixed screen coordinates independent of input placement, investigate raster coverage, tile resolve/writeback and transfer synchronization. If raw, sum and exponent pass but predicate/sanitizer fail, examine selection lowering and actual binary. A failure of constant output or single RT points elsewhere than sanitizer arithmetic alone. Clear vs Load distinguishes the pre-clear seed from actual cleared-but-unwritten pixels. Inspect exact selected code and state before proposing a scoped regression. No production fix until reproduced.

Normal scene instrumentation is passive. New selection records up to two earliest full XR commands per SID before72s and one in each 72–78/78–85/85–95s phase, for up to three SIDs. It records first/last direct surface ops and up to eight upstream resource-level dependency candidates, exact wrapper/native BO generation, format/mip/layer, transfer history, geometry, clears, store/DC, and accepted effective RT0 color mask. Existing batch/attachment/submission/fence records remain available for selected commands. A lightweight ledger records the last accepted potential stored XR writer across early commands, including clear and blit, and reports sample/last-writer commits, op, masks, resource and generation/submission counters with existing XR handoff. Nonblocking lock and bounded early window; later records may refer to the latest *recorded early* candidate, not a newer command. An accepted candidate is not proof of fragment coverage/writeback; actual batch and content witnesses are required. Full-size IOSurface import/shadow and final release log native IDs/BO generation. The inherited optional post-fence GPU input readback is disabled. The inherited direct-surface full-hash diagnostic uses AvoidSync and only locks its bounded sampled frames. There is no new normal-scene render behavior, forced GPU completion or display programming.

## Separate early-readback image

No offscreen tests run automatically in this variant. It uses the same early provenance selection but deliberately reads actual candidate FP16 source base views before selected operations, and selected written destinations afterward; three source and three output snapshots per early phase (up to24 total), full <=65536 pixels otherwise seven evenly spaced rows, exact raw representative words and counts of nonfinite lanes/pixels/alpha, zero RGB and read errors. Each source is linked to its slot and view/BO metadata. These transfers may flush/complete pending batches and alter validity or display behavior. A positive nonfinite count is evidence in that sampled region; a zero count does not exclude other levels/layers/regions or unsampled GPU values. Normal-scene passive image is the comparison. Do not infer the case9 defect caused black display unless matching actual live input and producer evidence establishes the dependency.

## Offline validation

- Exact K447 audit passes both integrity and per-case counts, 69/70 blobs, selected FS binary joins, calibrated opaque-black full-plane hash and 65 exact presentation joins. Existing K447 actual case9 FS is byte-identical to finite case7 and selected live Isrc; case10 raw binary lacks sanitizer additions/MUX.
- Independently generate diagnostic AIR from private validated original module, translate and compile native FP16 diagnostics. Actual capture ISA remains private. Branch derivative differs in comparison/MUX arrangement; strict derivative matches original offline machine code. Independent half oracle models finite/Inf/NaN and sum overflow.
- Host early selector tests phase budgets, direct-source candidate graph, accepted mask/store/clear and failed-op exclusion. Full mask/output parser tests lossless zlib decoding and rejection of missing/truncated records. Previous validated view and spatial oracle checks retained.
- Exact raw K447 Gallium relink matched before replacing only native target object for write-mask observation. Signed K448 Gallium SHA256 `1558fe7d56060395272c4c31f5ee0da83c213c33421186abae079821936317e4` identical both images; existing K441 lowering and native shader compiler preserved. Both cross builds and signatures pass; exact base boot, APFS inventory (only /bin/lapis_content_test, /lib/HakiosMetal.bundle/HakiosMetal, /lib/liblapis_gallium.dylib), ADT/boot arguments/Android tail checked. No kernel, modem, CPU fallback, panel/brightness or storage policy change. New hardware results remain pending.
- Full gzip and four ZIP parts for each image reconstructed byte-for-byte. Mobile preparation blocks verified locally. Private original AIR, generated private variants, raw logs/maps, images and stock backups remain local and excluded from GitHub.

The extended regression investigation prioritizes an exact original [K429 historical A/B run](VISUAL-REGRESSION.md) before K448 primary. Restore stock between runs, then test active early-readback separately if needed. See [K429 mobile commands](historical-mobile.md), [K448 mobile commands](mobile.md), [artifact checksums](ARTIFACTS.md) and the [upstream UEFI review](UPSTREAM-UEFI.md).

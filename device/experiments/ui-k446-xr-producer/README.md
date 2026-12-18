# K446 XR-to-RGBA16Float producer isolation

K445 [hardware findings](K445-result.md) locate the earliest observed zero transition at the XR-to-float producer (operations 4/5). Their expected output is still unresolved. Both the previous mip oracle and the view/mip-chain fixes are hardware validated. K446 keeps the renderer decisions and investigates the earlier producer.

## One image, two distinct types of evidence

The live path stays passive. The first late command (>=125 seconds) must contain the known TimgA2Xhfcu_Isrc XR-to-RGBA16Float direct input writer feeding the selected adjacent-mip blur producer and a following XR consumer. The selection rejects unrelated blur paths. It records the K445 dependency/attachment/BO/transfer/viewport metadata and adds, for the actual selected upstream draws and XR consumers:

- Effective native color output mask and independent blend factors/functions, vertex attribute layouts, indexed vs non-indexed state, primitive, vertex/instance counts, base offsets, culling/raster discard, native scissor, exact layer/mip and descriptor swizzle and sampler wrap/normalization/LOD/filter.
- At the corresponding draw, bounded exact runtime AIR bytes, post-specialization NIR text from the actual stage (including cached NIR), supplied function constants and known folded-buffer mask. The actual bound CPU buffers are sampled starting at their binding offsets (up to 4096 bytes per VS slot and 512 per FS slot, at most eight per stage), plus indices when present. CPU data does not prove the GPU consumed the same contents.
- Native compiler instrumentation records exact cached or fresh Valhall binary bytes for the target stage names before the binary is released, keyed by shader pool GPU address. The actual draw logs the selected VS/FS binary addresses. The address joins are required before using a binary as the exact shader; a missed name/variant or capped blob is an explicit uncertainty. `extract-blobs.py` validates byte counts, offsets and FNV tags, and can extract to a private directory. Raw shader modules and raw SWEETLOG remain private. Total per-process blob bytes bounded independently (AIR 128 KiB, NIR 64 KiB, META 16 KiB, ISA 64 KiB, BUF 96 KiB); no new readback, flush, wait, resolve or resource replacement in the normal scene. Logging and shader capture can change CPU timing and cache identity. Preserve existing caches.

The **offscreen fixture** runs in nine isolated children starting at 60 seconds. It uses private destination textures and never presents them. It has intentional CPU data upload, readback and bounded command completion. Source known spatial quadrant pattern has distinct RGB lanes (0.25/0.5/0.75) and alpha1, with independently rounded RGBA16F oracle. The imported XR source has the live dimensions, format, row pitch and slot3. The ordinary explicit nearest sampler is bound at slot1, normalized, mip0, clamp-to-edge. Destination dimensions, formats, two-RT arrangement and load/store sequence reproduce the active geometry extent; the actual original shader and vertex input layout may differ. The fixture writes the first 632 columns in two passes, preserves eight columns at right, then samples the entire output using a separate consumer RT. Each checked RT has 819200 defined lanes, including the preserved strip. Pixel oracles cover all lanes. No assumptions about RT1 pixels with an RT0-only diagnostic shader.

| Case | Change | Expected interpretation |
|---|---|---|
| 0 | XR IOSurface, two RGBA16F RTs, Clear then Load, RT1 DontCare, batched, centered sample | Baseline, exact known output on both stages |
| 1 | RGBA16Float source, ordinary shared backing | Compare with case6 to isolate format for equivalent nonzero data |
| 2 | Single RT0 | Compare case0, isolate presence of RT1 |
| 3 | RT0 starts Load with 0.125 seed | Compare case0, preserved strip must keep seed |
| 4 | RT1 Store | Compare case0, isolate store action |
| 5 | Separate command buffers/waits | Compare case0, isolate producer/consumer scheduling |
| 6 | XR ordinary shared backing instead of IOSurface import | Compare case0, isolate backing/import; compare case1 for format |
| 7 | Pixel-space vertex buffer slot1 and scale/translation UBO slot2 | Compare case0, isolate a calibrated buffer-driven transform versus vertex-ID fullscreen producer |
| 8 | Constant nonzero fragment output with buffered geometry | Compare case7, isolate sampling from coverage/RT0 write |

Cases 7/8 are independently constructed geometry controls and do not pretend to reproduce VfxU10Xh. Actual shader vs minimal shader and exact live blend/coverage reproduction remain pending until the target runtime AIR/NIR and full vertex data are captured. The normal source may intentionally produce transparent output. If the minimal XR import fails but private XR and half controls pass, investigate GPU-visible import/descriptor/cache handling. If MRT/DontCare fails while single RT passes, isolate attachment/writeback; if only batched fails investigate producer-consumer ordering. If buffer transform fails but fullscreen passes, inspect vertex fetch/UBO and rasterization; if constant passes but sample fails, focus on shader binding/sampling. If all synthetic tests pass, compare the actual producer instructions, transforms, geometry and layer input semantics before creating the exact live-path oracle. A failed initialization or source validation is a separate setup outcome, not a pixel failure.

Results are retained in slots11–19 (individual pixel counts when reached), slot29 (spawn, wait, time, signal, initialization bitmasks), slot30 (done/pass masks) and slot31 (K446 marker). All child exits also appear in console. Existing allocator slots27–28 untouched. Nine isolated children use <=25s timeout each. No generic mip sweep. If normal UI remains frozen, perform gestures as requested and collect early to preserve actual shader bytes.

## Offline checks

- Both private captures pass the exact audit script; 52 passive and 42 active swapwait/swap/memory joins. No physical scanout identity established.
- Reproduced exact K445 raw Gallium relink byte-for-byte before rebuilding target, Valhall11 command stream and pan_shader objects with metadata instrumentation. Existing K441 lowering remains in the common archive. Signed Gallium SHA256 `e06167f1dc9ba2bef889f4c659056ed302d91b4781257994604ba48e4f174235`.
- AIR interface for synthetic sample proves texture3/sampler1; native K441 lowering produces handle 0x20031801 and Valhall TEX_SINGLE, output RT0. Independently verified f32 centered UV/nearest mapping for all source and consumer rows/columns and UNORM16→half rounding. Buffer vertex and constant fragment AIR translate successfully. Native exact live shader analysis deferred pending capture.
- Host focus test selects the actual XR input family, skips a later rebased mip1 writer and rejects a missing-producer graph. Private blob parser rejects truncated/out-of-order records. Existing K443 native view contract and K444 spatial oracle pass offline.
- Cross build and signing pass, exact K445 boot baseline, APFS inventory (only three changed paths), ADT, bootargs, Android tail, full image and compression checks pass. No kernel or modem, display, brightness, CPU fallback, shader sampling defaults or storage changes. No hardware validation of new fixtures until owner's experiment.
- Both gzip and four ZIP workflows reconstructed and checked byte-for-byte. All mobile preparation commands exercised in temporary local Downloads equivalents.

Use [mobile commands](mobile.md) and [hashes](ARTIFACTS.md). One image is enough for the next hardware run. Record whether the display is black from boot or changes later, and whether the interface updates or flickers during the 125–155 second window. Return the private log and independently restore stock.

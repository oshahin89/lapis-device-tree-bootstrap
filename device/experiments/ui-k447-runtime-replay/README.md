# K447 actual runtime XR producer replay

[K446 report](K446-result.md) confirms all nine generic tests and independently decodes the actual 26-pixel indexed producer. The original exact AIR is available now, with no function constants or folded known buffer. K447 tests the original VfxU10Xh + TimgA2Xhfcu_Isrc pair with controlled source values and actual captured vertex data, matrix, UV transform, uniform, bias, index list and binding offsets. Prior K441–K444 validated renderer corrections are retained.

## Exact private replay and independent oracle

The private input generator verifies the original capture size/SHA, all 27 blobs (26 valid), exact original AIR bytes and the actual FS native binaries, checks overlap consistency of captured arena regions, then generates a private header containing only the required runtime modules and buffer ranges. The source repository has no original AIR or ISA data. Module payloads are verified again through the Metal library function's bitcodeData before the fixture can run. The original modules are passed byte-for-byte in the exact baseline. Two separately named diagnostics are derived from original AIR locally: explicit LOD0 instead of txb, and raw FP16 sample returned without the sanitizer. They are compiled and checked independently; never substitute them for the original replay.

The baseline uses original vertex/index offsets in a zero-initialized 262144-byte arena, then copies all consumed data. Exact op16 has 24 indices, stride48, 16 vertices and covers 26 pixels in a 192x192 destination (x126–151,y0). The CPU oracle independently rasterizes the triangles, interpolates UV and checks that both linear and nearest footprints stay inside a known spatial band for every covered sample. For untouched pixels, RT0 Load must preserve a 0.125 all-lane seed. Expected bright and near-black XR UNORM16 values are independently rounded to binary16. The half source uses the equivalent rounded values. All 147456 lanes of output (36864 pixels) are validated per case, including alpha, outside-coverage preservation and number of changed pixels. The original K446 output itself was not sampled; seed and spatial source colors are deliberate calibrated inputs. RT1 has no writes and DontCare store, as in the actual live draw. No oracle for undefined RT1 pixels is asserted.

| Case | Configuration | Isolated comparison |
|---|---|---|
| 0 | Original exact indexed producer, bright XR IOSurface, actual linear normalized sampler0 and -16 bias, two RTs/Load | Reference |
| 1 | Near-black XR (raw 256–512, opaque alpha) | Source magnitude vs case0 |
| 2 | Equivalent RGBA16Float source | Format vs case11, with equivalent ordinary shared backing |
| 3 | Original txb with bias UBO0 | Same single-mip sampling vs case1 |
| 4 | Calibrated nearest sampler0, otherwise case1 | Filter pair comparison, known plateaus avoid interpolation ambiguity |
| 5 | Derived explicit LOD0 sampler with original geometry/near-black source | Bias opcode lowering vs case1, UBO remains -16 but unused |
| 6 | Derived raw-sample output with original geometry/near-black source | Isolate sanitizer vs case1 |
| 7 | Original vertex/fragment, calibrated fullscreen geometry and identity MVP | Exact partial geometry vs full coverage; four constant UV bands |
| 8 | Original near-black exact geometry, single RT | Attachment presence vs case1 |
| 9 | Original sanitizer with half source, calibrated fullscreen bands and nearest | Controlled RGB Inf, alpha NaN, finite half-sum overflow, ordinary finite |
| 10 | Same exceptional source/geometry with raw sample output | Separate actual sampling/RT writeback from sanitizer behavior |
| 11 | Original near-black XR ordinary shared texture | Backing/import vs case1; format vs case2 |

Exceptional cases form their own pair. Expected raw NaN classification ignores payload but preserves finite and signed-Inf values; sanitizer expects zero RGB and alpha1 for the three nonfinite/overflow bands and original finite output for the fourth. Should hardware canonicalize or reject nonfinite samples at an earlier step, raw case10 and source check expose that, and the mathematical sanitizer oracle can be interpreted accordingly. If the exact original replay passes, preserve its implementation. If only exact geometry fails while fullscreen passes, inspect actual vertex attributes/linkage and coverage. If only FP16 txb fails vs explicit LOD, the next scoped investigation is bias/native lowering. If raw passes and sanitized fails, inspect exponent/mux/packing. Any source/library/pipeline/command failure is distinct from a valid pixel mismatch.

All 12 children are separately supervised and named, with 15-second timeout (normally complete considerably sooner). Boot execution starts at 60 seconds and never presents the offscreen results. Retained slots11–22 give verified per-case counts when reached, 29 contains spawn/wait/timeout/signal/init/setup masks, 30 done/pass, 31 build identity. No generic mip or K446 synthetic rerun.

## Passive actual runtime and display witnesses

The K446 live trace remains passive. Existing byte-tagged AIR/NIR/geometry logging now writes each bounded line in one syscall. A bounded native registry records actual compiled code allocation length for fresh and disk-cache variants. At the actual selected draw it joins address, BO handle/generation and exact length, then copies only within an already mapped shader code BO. If metadata is absent, mapped bounds fail or a blob is capped, it emits a missing/omitted record. It neither maps additional BOs nor waits for GPU execution. Replay children also record exact selected binary/state joins with unique synthetic commit keys and without dumping their known AIR/vertex data again. Blob integrity still requires validation; single writes mitigate, but cannot guarantee against, console interleaving.

Early up to24 and late up to8 XR grid statistics are emitted inside the existing valid mapped XR witness, same 12x12 grid. RGB range, number of black pixels, max RGB<=512 count, alpha0 count are keyed to SID/c/tag; only correlate with the matching successful tl:X seed/status. They add sparse CPU reads, no new IOSurface synchronization or display programming. The physical black-from-boot report and stable calibrated black fingerprint remain separate from the late producer draw. No forced rendering, frame substitution or speculative production fix.

## Offline validation and packaging

- Exact K446 capture audited; all 18 comparisons and 26/27 blob statuses verified. Exact selected fragment binary addresses match, missing VS native binary remains missing.
- Private input tool validates original AIR, reconstructs exact geometry and read ranges, verifies 26 covered op16 pixels and 65536 op17 pixels, derives and independently compiles diagnostic AIR. Both actual FS binary disassemblies show FP16 computed-bias texture3/sampler0 writes, op17 additionally has coordinate clamp. K441 offline lowering verifies original/derived native FP16 instructions, explicit LOD0 in only the LOD derivative, and absence of exponent-mask sequence in the raw derivative. Native variant runtime identity is separately captured.
- Exact K446 raw Gallium relink matched byte-for-byte; signed K447 Gallium SHA256 `a8c5036cfbe1c889ae95d5c86dca5b34f6fe90193d6989076d33daf3e7ee8935`. Only three instrumented native objects rebuilt, same K441 lowering. Cross compile and signature checks, exact baseline and APFS inventory, ADT, boot arguments and Android tail verification passed. Three changed image files: /bin/lapis_content_test, /lib/HakiosMetal.bundle/HakiosMetal, /lib/liblapis_gallium.dylib. Kernel, display, modem, CPU fallback, Android and shader sampling decisions unchanged. No hardware tests of original replay yet.
- Private image and gzip/four-part ZIP verification, complete preparation blocks checked on the host. All capture-derived headers, logs, disassembly and images remain private local artifacts. Rebuild requires the authorized exact K446 SWEETLOG supplied privately to build.sh; the public source alone does not reproduce proprietary shader inputs.

Follow [Termux commands](mobile.md), [image/archive checksums](ARTIFACTS.md). Report screen behavior from startup and after gestures at 125–155 seconds. Return the private capture promptly after testing and restore stock independently.

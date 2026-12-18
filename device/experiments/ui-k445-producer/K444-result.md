# K444 hardware result

The owner observed the frozen Lock Screen in both tests and independently restored stock boot. UIKit activity remains present. These captures do not establish a general system freeze.

## Independent capture validation

Both files are 4,198,400 bytes. SWEETLOG v1 and K439REC1 headers and all fixed-record padding validate. The original captures remain private.

| Capture | SHA-256 | Cumulative bytes | Flushes | Overwritten | SBIconScrollView occurrences |
|---|---|---:|---:|---:|---:|
| Spatial | `01df10f4a337bac1f2b9c484adb800de3908aa8ee2415edee458a7699fade052` | 4053631 | 485 | 0 | 521 |
| Readback | `d0d29a4418b48b8ef5ff7da5f96ae2e43163dd4d0b0a88615a0cba7d11e2293e` | 4363842 | 448 | 169538 | 629 |

Both retain all 18 successful child outcomes (slots 8–24 and 31): full-range zero-border and edge controls, native view/rebase, all eight isolated filtered chain permutations, original integer fetch and chain, centered fractional LOD16, native control, Store, RT2 BGRA and RT2 XR. Both full-range spatial masks are `3f`; rebase `3f`, view-contract `1`; chain `done=ff pass=ff`. No timeout or spawn failure. Groups create/destroy 21/20, retired 0, recycled 543; tail 72 in Spatial, 70 in Readback. Allocation-failure slot 28 is empty. Readback lost 169538 earliest bytes; retained records do not recover arbitrary overwritten console output.

## The first observed zero source

The selected BackBoard command is 127030073 (127.030073 seconds). It starts between UIKit sendEvent records 127017349 and 127034074. It completes at 127186278 with 109 operations, 15 submissions, fence=1, result=0, failure=0 and targets 0 and 4. Delivery of touch is established; an exact layer-to-command causal join is not.

Native RGBA16Float BO345 generation 2 is 704x320, mip range 0–5, layer 0. The last recorded writer of its base mip is operation 15 (draw, RT0 cleared, RT1 DontCare load and store, framebuffer fetch mask 0). The trace shows RT0 mip0 and separate RT1. The readback at the beginning of operation 16 flushes batch 8, with attachment/writeback masks 03/03, RT0 the same resource at level 0. Group 1 sequence 783 submits and completes successfully. This identifies the mip-0 producer candidate; the batch flush was triggered by op16 and is not itself the producer. The clear color, shader identity and input bindings for op15 are missing in the selective K444 trace. Neither its required expected pixel values nor its actual upstream producer graph can be recovered from these records.

Operations 16–20 request CPU-side LOD 0–4 into destination levels 1–5. All 17 readbacks validate their word count, digest and return code. All 8,816 half words are zero, including alpha. Before op16, two 4x4 regions of mip0 (corner and center) are zero. Mips 4 and 5 are fully read and are entirely zero; lower levels are sampled only. Seven same-region producer/consumer pairs match exactly. This is consistent with propagation from a transparent source. Whether transparency was expected is unknown. K444 readbacks flush and wait, so this evidence is specific to that active run.

## Upstream and downstream relationships

Operations 5 and 6 sample BO176 generation 5, mip 0 layer 0, slot 3, and attach the same resource at RT0. RT1 is BO329 generation 2. No recorded input edge links either output to op15; the earlier BO176 alias is a candidate for further tracing, not evidence of dependency or an invalid feedback loop. K444 did not capture clear/upload/import/copy histories or wrapper allocation generations for the op15 inputs.

Operations 21–24 sample BO345 generation 2, mip0–5 layer0, slot3, and attach BO62 generation0 mip0 as RT0 (XR), BO46 generation1 as RT1 and BO47 generation1 as RT2. RT0 stores; RT1/2 have DontCare store. The K444 predicate required an exact `+glass_background_cr_lph(` shader-name substring in addition to resource, slot and target format. The visible resource and Store predicates match; the actual names were not captured. No glass payload was recorded and the selected commit has no exact SID4 `tl: X` record. Thus no direct join from that command to a physical presentation can be claimed. Other retained SID4 records show stable sampled content fingerprints, which cannot identify a complete frame or establish physical scanout.

The priority is to discover the real mip0 writer input and expected content, then independently inspect the XR consumer output and presentation. The pinned iDroid comparison informs tracking exact subresources and in-place behavior; no Vulkan-specific implementation is imported. The validated K441 table-7 and K443 scoped views remain unchanged. No production fix is justified yet.

Run `audit-k444.py` with the Spatial and Readback capture paths to reproduce the sanitized summary. The earlier `ui-k444-spatial/audit-readback.py` independently verifies the seven region comparisons.

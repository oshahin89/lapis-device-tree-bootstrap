# K450 consolidated hardware findings

Baseline main `88479510a2b054343989246e297310abf9eaa4cb`. [Image and component manifest](../ui-k450-completion/ARTIFACTS.md).
All three original 67,108,864-byte image hashes were rechecked. Isolated uses the K449 pool candidate, both live builds use the earlier allocator. No changes to these images.

|Run|Private capture SHA-256|Payload / flushes|Valid BLOB records|Owner observation|
|---|---|---:|---:|---|
|Isolated|edc23fb9e1954697424295aad467274f07c7b9c07e7008275ef86a94a0df5b3c|3115615 / 401|45/45|Dim frozen Lock Screen|
|Passive|66380920579901f03b9e08f717025e810a76ec0200aa57530848a368c5dceff4|3705544 / 403|80/80|Frozen Lock Screen|
|Active|eeb1a78e07ec3a24c17a00b61513e2bf8356f6eac4618269e6d4048cb3a9cb25|3595952 / 391|53/53|Frozen Lock Screen|

Only Active had an owner-supplied digest. The other two are local evidence pins. Each file is 4,198,400 bytes, SWEETLOG v1, 4,194,304-byte ring, K439REC1 fixed records, no wrap. Decode only the indicated payload after header byte 4095. The unused ring tail contains older data. Even without wrap a console line can be interleaved or omitted.

## CPU reconstruction of command 161389881

The phase-2 selector clock reads 161389885 with touch seen at 160661178 microseconds. Selection and commit clocks differ by 4 us. The 159-op command ended at 161571385, fence 1, result 0, failures 0, 64 submissions. Major is UINT32_MAX. No major probe or matched source capture exists.

* Ops 32–36 target SID1. Op36 is the last planned SID1 draw before the reads, accepted with RT0 mask f and Store. Batch 3716 emitted under the op37 key actually targets BO64g0, BO58g2 and BO59g2. Independently unpacked Mesa v11 FBD bounds 0..1241 × 0..2687, tile area 512, three write-enabled targets with strides 9984/9984/4992. Trace reports RT0 preload, RT1/2 clear, no discard, masks 18/4/0/1c. Flush attribution alone cannot identify individual contributing draws. No packed small-target FBD survived. The tile-enable diagnostic prints a literal 0/0.
* Isrc input is SID1, slot 3, BO64g0, plane/layer/mip/offset 0, 1242×2688, format 552/60, pitch 9984, identity swizzle. Both draws bind matching VfxU10Xh / TimgA2Xhfcu_Isrc native addresses fff44700/fff44900 and byte-identical stage blobs. SHA-256 for the VS is 1461a53447fcd1ef0ee1ee58ef97e27617320fbc87be6a59ff3b50aa6ab35d8c and FS d8a00962efbb03959cd220337b1e60c97dad412388b4437358cc8cab7fe1438f.
* Indexed triangle lists use 48 and 12 uint16 indices at 59664 and 60144. All accesses fit the captured stride-48 attributes at 0/16/32. Slot 2 matrix maps to screen (x−580,y−1092), z=0,w=1. Slot 3 scales UV by approximately (1/1242,1/2688), no translation. Scissor and viewport cover 64×192. Native cull and rasterizer discard are off. Noperspective interpolation, normalized linear sampler 0, mip filter 2, wrap 2/2/2, fragment bias −16 with only level 0 visible. NIR samples FP16 with txb, sanitizes exceptional sums and alpha, writes xyzw without kill. Finite UNORM16 values cannot overflow that sum. CPU-bound constants do not prove what the GPU consumed.
* Independent pixel-center masks before depth/stencil cover **4,949** and **7,980** pixels. Overlap 641, union 12,288. Ideal source tap bounds x 1160..1241 and y 2184..2542 / 2184..2563 inclusive. Rounding close to texel centers matters. Op38 pixel (0,0) projects near (1161,2185) in source edge coordinates. If its four taps have opaque alpha, a surviving write should have half alpha 3c00 even for black RGB. The exact taps, depth/stencil results and GPU-visible constants are absent. SID1 grids at 160609836 and 162056398 show 144 black RGB samples each with zero alpha-zero samples. Neither constrains those taps during op37/38, particularly after intervening writes.
* Destination BO307g4, RT0, mip/layer/plane/offset 0, format 115/56, pitch 512, alpha included. Op37 clears zero, op38 loads, both store, independent blend off, mask f. RT1 BO123g4 has mask 0 and DontCare store. Pre-op37 validity is 0, so that snapshot has no defined-content guarantee. All four 98,304-byte snapshots including op39 input are bytewise zero, FNV ccea9dc5. The output was already zero after op37. No operation is yet proven to be the first incorrect one.
* Op39 reads BO307g4, writes BO952g2 mip0, 128×320. Ops 40–44 target levels 1–5 with byte offsets 327680,409600,430080,435200,436480. All six levels are bytewise zero after production and as observed at glass. Effective shader-selected LOD remains unknown. Op45 reads this resource, targets **offscreen SID0** BO852g5, 576×384 XR, pitch 4608. The entire sampled 83×379 region was zero before and after. Ops 46–47 also target it. A later SID1 draw is insufficient evidence that this exact output reached a swap.
* All 18 observations passed offset, compressed and raw FNV, zlib termination, byte length and complete zero-byte checks, rc=0. Submission counters advanced by nine across observer intervals totaling 13,322,000 ns. This run perturbs ordering. It cannot substitute for passive evidence.

## Isolated

Eight children, wait mask ff, signal mask 40, done/pass ff/bf. Six independent runs 2/16/2/16/16/2 passed. Fresh same-group case 2 passed, then case 16 died. Both reused-resource runs passed. Nine complete pairs of pixel and mask maps match the independent half oracle across **1,327,104 lanes**. No coverage inference for run 7.

PID 396 reached four source checks and the object marker with different src/dst/aux/arena addresses from run 6. The fresh pair shares a device but uses per-run autorelease pools. Queue/sampler creation, target upload, encoding and commit follow that marker. Group 2 incarnation 10 ended at sequence 2 with both observed cleans confirmed and fatal=0. No third submission is seen, unlike the successful reused pair. SIGSEGV namespace 2 code b has no user PC, FAR or stack in this capture. The kernel reporting address is not a faulting userspace instruction. A lifetime issue is possible, unproven.

The separate stale event was incarnation 5, **40-byte seq 1 before run 1**, cleaned 4/1, done 1. Both signed differences in lg_done_seen are zero. It skipped a clean despite crossing group lifetimes. The 472-byte seq 2 requested and confirmed a clean, run 1 passed. This is a real bookkeeping defect with no demonstrated pixel consequence. The isolated host candidate checks incarnation before and under the mutex, preserving within-lifetime deduplication. It intentionally leaves unconfirmed-clean policy unchanged. It has not shipped. Investigate concurrent teardown independently before production adoption.

|Last retained summary|Requested = confirmed|Skipped|Stale|waiterr|
|---|---:|---:|---:|---:|
|Isolated|3962|1175|1|3128|
|Passive|5943|1225|0|4091|
|Active|6161|1007|0|4280|

These are sampled counters. K450 counts every non-successful group wait, including deadline expiry (−1, including zero-budget polling), fatal (−2) and inactive/invalid (−3). The DRM fence path passes zero for no remaining deadline. Of the first 32 details per run, 31/31/30 parse as −1 and one per run as −2 in the deliberate unbound-address self-test, followed by 10/10 successful recovery. One Active line is interleaved. Full totals cannot be classified by reason. No evidence of thousands of failed rendering jobs.

## Visible progression and panel

SBIconScrollView occurrences 194/388/136, parsed horizontal offsets 414–828 / 414–828 / 0–414. These establish state activity, not one frame per event. Fixed slots retain phases 0–4, slot 5 contains a view record. No complete sixth phase is claimed.

* Active has nine retained writer/command/XR joins. SID1 generations 381,557,919,1085 have tag f3221845. SID4 generations 401,407,601,908,1109 have 39167627. All nine triples agree. Passive SID1 has 9b67fa42, SID3 f3221845. Nine of ten triples agree, the remaining SID3 triple is 187/187/188. A generation tracks accepted work, not fragment writes.
* Exact unique swap ID, same SID, status-zero wait, ordered swap and graphics presentation yield 63/52/56 joins. Most frequent tuples (source → layer-0 conversion → mapped post-composition) are Isolated SID1 e0e5a3d8 → baa8ba62 → ca608231 (27), Passive SID1 9b67fa42 → eaec4f31 → fed5fa28 (25), Active SID4 39167627 → 7a72b57d → 16457274 (27). Active SID1 f3221845 → 845c3305 → 845c3305 occurs 19 times. Neighbor swaps 545 and 549 at 161329604 and 163517250 are SID4. No unique command-to-swap link for the selected glass draw. Different layer and composed tags can arise from composition. Mapped memory is not physical scanout.
* Taken DBV log ranges 979–3366 (12), 875–4095 (192), 1117–4095 (110). Passive/Active panel probes report auto on and high raw levels (3749–4095 / 3956–4095). Sampling windows differ. No photometry or physical flicker timestamps. Stable XR samples upstream of presentation justify testing actual producer writes before changing the panel.

## Cache preflight

All requested COLD, all **NOT_VERIFIED_COLD**. Previous files/bytes 8758/23263890, 9215/24218044, 9234/24243748. Active start 20693412, failure 21141165, graphics 26130532, first persistent lookups 28126436/28135003 microseconds. Passive and Active first BackBoard lookups hit both caches. Isolated initial misses do not establish cold. No slot 20 snapshot. The zero post-count fields on failure were initialized counters, not an inventory. Missing marker is a second witness problem. K450 collapsed open failure, read failure and empty read.

All caches were below 384 MiB. COLD extra=0. K450 explicitly sets ENOSPC if RAMFS used >1792 MiB **or** available <256 MiB. No failing statfs operands were logged. XNU reference cb208eddb408e8c95f3f4fe090e7b1a6e65e1685 bsd/miscfs/ramfs/ramfs.c charges 16 KiB pages, xattrs and slot tables with a half-max_mem quota. With logged 6143 MiB and that implementation, low quota free space would also exceed the used threshold. Quota free space does not measure physical VM pressure. No observed arithmetic overflow.

var_store reference 62e09f850f1f713192228cb9031da256033ede93 init/var_store.c uses two independent 2 GiB slots, a 4096-byte header, logical payloads, links, paths, ACL/xattrs, directory-time records and padding. Loaded generations 407/408/409 logged 1552387640/1540694496/1552509984 serialized bytes. Active restored 1532736245 file bytes. 9234 separate nonempty tiny files alone would occupy at least 151289856 RAMFS bytes at 16 KiB each. The proxy can substantially overstate serialized size. The flash slot was not proven full. The prior slot size cannot safely authorize a new archive. No snapshot deletion or safety limit increase.

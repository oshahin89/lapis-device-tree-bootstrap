# K451 independent evidence

All inputs are the original private captures. Reproduce with `python3 audit.py <C> <L> <I>` from the repository root using the script's full relative path. Input order is immaterial. The audit checks the exact file SHA, SWEETLOG v1 header, 4,194,304-byte ring, K439REC1 trailer slots, ordering, blob byte offsets and checksums, zlib map lengths and tags, original oracle and packed v11 descriptors. Each file is 4,198,400 bytes including the 4,096-byte header. None wrapped. Console lines can still interleave. No attempt was made to identify binaries from filenames alone. The runtime build records identify the experiment, not a cryptographic readback of the running partition.

| Variant | SHA-256 | Payload / flushes | Valid K446 blobs | First BB NIR / native | Physical observation |
|---|---|---:|---:|---|---|
| C | 77be135f2cad7df4083de25028b989ae1de53fef7961ed3c02193666c20a49d5 | 3584182 / 432 | 91/91 | miss / miss | frozen, flickering |
| L | f2b61f997627878b66f7245dfd7e80988f376833c7b5fab1246d76059c773799 | 2728548 / 397 | 0 emitted | miss / miss | frozen |
| I | 000ab6e41262d09ca5b55e4e5fbbbd953c6bea9b4121fcc7f15895a51c875187 | 3083880 / 451 | 50/50 | hit / hit | frozen |

WARM was not tested. The first-hit report applies to I alone. The precise cache state in all three is NOT_VERIFIED_COLD.

## Isolated results and confidence

Eight children completed ten runs. Child mask ff/fb, signal, timeout, setup, init and spawn failures zero. Run 7 finished. Six independent groups ran 2/16/2/16/16/2, followed by pairs 2/16 with fresh resources then reused resources. Twenty lossless maps validated. Run 2 alone failed. In case 2 a uniform infinite RGB input with finite unit alpha makes the sum nonfinite. The captured Isrc path should output raw half words 0000 0000 0000 3c00. At 33,752 pixels all words match. Exactly 3,112 pixels equal 3000 in all four lanes (mask 0x3f), i.e. 12,448 lane mismatches, with no other error class, no clear sentinel and no nonfinite output. In this Load case the upload and preserved value coincide. A valid pixel value does not prove its origin.

Complete run-length map, zero-based, half-open. Unlisted pixels match. There are 389 aligned 64-byte groups.

| y | x |
|---|---|
| [0,6), [8,10), [128,160), [161,163) | [128,192) |
| [6,8), [10,15), [16,17), [18,20), [163,164) | [128,160) |
| [15,16) | [136,144), [152,160) |
| [160,161) | [136,192) |

Mesa 26.3.1 src/panfrost/lib/pan_desc.h:358 pan_effective_tile_block_size maps decoded area 1024 to **32×32**. The old 16×16 reports are software bins. Tile (4,0) held 592 errors, (5,0) 256, (4,4) and (5,4) 1024 each, (4,5) 120 and (5,5) 96. This excludes a map consisting solely of intact whole tiles. No captured hardware execution bitmap proves which fragments ran.

The captured op2 draw has 24 uint16 indices at byte 44384, two triangles per stripe, identity clip transform, 192×192 viewport and scissor, no cull or raster discard, no depth/stencil attachment. check-observer.py checks one hit per pixel center from the archived indices. The captured native shader hashes across all ten draws are VS 1461a53447fcd1ef0ee1ee58ef97e27617320fbc87be6a59ff3b50aa6ab35d8c and FS d8a00962efbb03959cd220337b1e60c97dad412388b4437358cc8cab7fe1438f. Run 2 VS ffff8580 and FS ffff8400 correspond to VfxU10Xh and TimgA2Xhfcu_Isrc. Source slot 3 is BO12 generation 1 format 56 mip/layer 0 and identity swizzle. Target resource 0x1020c9800 maps BO14 generation 1, VA 7ffffe578000, CPU map 0x10109c000, mip/layer/plane/offset 0, linear FP16, stride 1536. IDs and VAs are local to each lifetime. No shared ownership follows from equal numbers in different processes.

Run 2 and passing runs 0,5,6,8 have identical FBD and RT bytes (tags 0fcc3e63, 22337985, 49edb519). Packed bounds 0–191, two attachments. RT0 Load+Store, preload 1 clear 0 discard 0 write enable 1 mask f, blending off. RT1 API DontCare and mask zero, native clear and writeback enabled. No RT1 pixel oracle. Native clear=8 resolve=c describes intent only. K447 case 9 shares the fragment hash and first observed failure at x128 but lacked a full map. K449 case 2 retained the whole upload, case 16 retained 16,032 older uploaded values with zero clear sentinels. The K451-I case 16 runs all passed. See [K447](../ui-k448-nonfinite/K447-result.md) and [K449](../ui-k449-provenance/K449-consolidated-result.md).

Group 2 incarnation 6 on VM2 submitted sequence 2, stream 7ffffffb8000, 472 bytes. Batch 1 used timeline point 1. The target MAP, inspect and first errors appear **before** the first corresponding DONE record, IRQ 20600, clean 23 µs. Runs 0 and 5 logged DONE before MAP. Run 6 passed despite delayed DONE reporting in run 7. These events order software observations, not physical writes. A race is plausible. The point collision in [the reproducer](README.md) is independently demonstrated. Even with that shift a separately allocated CREATE_SIGNALED non-private BO timeline starting at zero can accept a transfer to 1. See pan_bo.c:75, panthor_kmod.c:444–458,852–878. Imported Lapis surfaces already reserve one at 568–575. The capture does not prove exclusive_vm for every allocation. The separate timeline is deliberately outside the VM-only change.

I recorded req/ok 6345/6345, noirq 0, skip 844, stale 0, waiterr 5576. C recorded 7638/7638 and L 1232/1232, both with zero stale. All three emitted 31 deadline returns (-1) and one -2 in the bounded sample, including intentional fault testing. No sampled -3. stage-kernel.py:62–65 counts all deadline returns including zero-budget polls, fatal -2 and invalid -3. The records omit requested wait budgets. Splitting totals retrospectively is impossible. One run cannot establish SIGSEGV resolution or rule out other lifetimes.

## Live and cache boundaries

Exact unique ordered wait→swap→present joins using ui-k439-display/audit-k438.py:27 total 33 C, 58 L, 52 I. SBIconScrollView counts 4, 0 and 137. L has 30 joins with SID4 fe83a6c1 → 1c2345c3 → 1c2345c3 and 18 SID1 7ebeee81 → 58fd22de → ecc6d079. Its retained SID1 writer/sample/newest triples agree at 14, 227, 537 and 963, SID4 at 15, 216, 526 and 937. No proof of every pixel, touch phase, scanout, or a unique link from the earlier blur to these swaps. Accepted DBV begins at 1346 in all three and declines. C and L also have later high requests. No calibrated panel luminance or flicker timing. See README for the missing L selection and replacement.

The original guard in ../shader-cache/budget.h checks RAMFS used+extra against 1,879,048,192 bytes. Flag 8 alone fired. RAMFS used C/L/I was 1,976,696,832 / 1,973,747,712 / 1,974,943,744. I available 1,245,757,440, extra 0, active 9,978 files and 26,165,891 bytes. The 256 MiB reserve passed. VM reported 264,540 free 16 KiB pages at that instant. These are distinct measurements. I's reference count was 1,562,653,688 payload and 1,562,660,864 disk bytes including 4096 header and rounded body. C and L disk estimates 1,571,045,376 and 1,561,460,736. They do not prove a later save fits.

The exact retained var_store.real SHA is 7149fd79adfc2d87f5acea4b1a693093fa639305f6d4816089ce1e40922604f8. The three locally available var_store.c versions differ. See [the serializer audit](../ui-k451-investigation/K451-build.md) for reference source, slot boundaries, metadata, hardlinks, ACL/xattr, timestamps and CRC validation. No verified matching deployed build or archive exists here. Keep the conservative gate. The synchronous post-restore rc runs count then cache-init then launchd. I start/end 24723573/25216522, BackBoard 29184599, first lookups 32615592/32629500, later compiles observed. The helper opens run/lapis-cache-init exclusively before counting and writes a failure receipt. Later open returned ENOENT. Cleanup or different path visibility remains possible. This is no proof of denied access. A future separate control should compare directory device/inode and boot nonce before launchd and at first lookup. Require COLD_READY, empty active paths, ordered startup, initial misses and both compilations. No deletion or guard changes.

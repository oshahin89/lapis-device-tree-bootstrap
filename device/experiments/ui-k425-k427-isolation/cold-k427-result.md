# Exact K427, cold shader cache: no recovery

The operator still saw flicker and no visible transitions. The complete
4,198,400-byte log was captured (517 flushes, no wrap, 28,786 lines).
Stock Android boot_a was restored and read back in full against the
original stock image.

State generation 373 was selected and the loader reported the completed
file/directory restore. Its bytes/entry count and timestamp match 371,
and the body was verified byte-for-byte before the test: same isolated
K425 starting payload, no K425 test-generated cache carried forward.
It started at zero NIR hits and then built one and two stages. Last
record: 281 built, 280 saved, 319 hits on newly written files. All three
logged specialization waits were ready (182, 43 and 35 ms), zero timeouts
and no GPU shader compilation failure identified. Generation 374's
readback-verified returned state contains 159 NIR v2 files, zero v1, and
83 Mesa subtree files created during this boot. There is no separate
Mesa binary hit counter. The AS2 startup fault and later nonfatal 0x858
were also present in other runs. GPU work continued to 467 seconds.

On K427 the physical freeze and flicker persist both warm and cold.
The screen ranged from the original stable but frozen K425 observation,
to its black warm repeat, to dim flicker with either cold build.
Cold K427's late sampled framebuffer alternates black and near-black;
the latter's XR center ffff04c206470523 converts to ff050604. Commanded
brightness also fell to 642 on this run, so the panel setting may add to
the dimness; it cannot account for the upstream near-black pixel values.
Twelve before/after cache samples are equal. Two matching
commit/group/sequence/IOSurface records connect the black tag f3221845
to swaps 105 and 145. The other settled producer tag is 3c423111. All
1,057 recorded completions have successful fences without a logged
omission. In this exact cold capture the logged Home-window hits landed
on the status-bar view; other captures reached the Home dock/icon list.
The earliest demonstrated bad output is still the produced XR surface
before scanout, not a validated bad intermediate or individual shader.

Both equivalent cold tests recompiled but failed to recover the visual
UI; cache isolation did not provide a meaningful or reproducible fix.
Do not reopen unless a controlled result contradicts this. Restore
original cache records from warm generation 370 while retaining the
latest unrelated state from 374, not by rolling back the entire archive.

## Reproduced test crash; staged offline tracking only

All 16 old Store reads matched, then the K427 test crashed with signal 11
again before any new draw result; blit was not reached and there is no
suite exit. The final diagnostic is the new BGRA pipeline link line.
There is no faulting userspace PC in the capture. The native linear
alignment is 64; its test pitch is 256, offset zero, allocation 16,384,
and the adapter's 64-row BGRA range fits exactly. That rules out a
straight pitch/length mismatch in this particular control, not a driver
fault. Neither startup caching nor the old Store checks explains the
repeatable test crash.

The offline test-only patch, applied on top of K427's hardware regression
patch, builds and signs without changing the Metal adapter (byte-identical).
It provides independently selectable draw and blit modes and markers
around binding/setup, encode, CPU update, completion and readback. Its
separate native control renders two known nonzero patterns, blits each to
a different IOSurface, and requires first-read pixel equality (including
previous destination preservation) in BGRA8 and XR10. It has not run on
the phone. Do not use prior zero-filled probe results as a GPU oracle.
A passing native control is a prerequisite to interpreting new private
intermediate results, not a proof of correct CoreAnimation composition.

K205 archive audit: all 39 Gallium imports from its Metal adapter exist
in modern Gallium. Symbol availability does not certify the ABI or
render correctness; producer state layouts, shader translation, tile
fetch/writeback and blending remain separate controlled comparisons.
K423's old-Gallium-only test and the current evidence don't warrant a
whole-K205 rollback. No rendering patch or further phone flash here.

Restoration completed: generation 375's entire archive body and finalized
inactive-slot header matched device readback. The cache record digests
match original generation 370, and all non-cache record bytes match
generation 374. Generation 374 was left intact as the alternate slot;
full stock boot_a still reads back exactly. No device reboot was needed
to install the state, and no new iOS image has been flashed.

Cold captures now establish an actual RT2 fetch on both builds. In K427
commit 116529739 (black at swap 105), Metal recorded fbfetch mask 04 on
ops 12/20/28, with the same full-size level-0 R32Float coverage resource
and XR target as op 0. The matching final GPU submit used group 1,
sequence 135; the batch reported all three attachments in writeback.
K425 cold also has three RT2 fetch records for its paired frame. Offline,
the installed QuartzCore path-blit AIR translated to a coherent
FRAG_RESULT_DATA2 fetch. This verifies that the use exists, not that the
tile reads the correct data. Next useful discriminator: independently
calibrated nonzero readback of the coverage resource before the path
consumer and of the actual XR output after it. The current private input
zero-equivalent samples still lack a valid positive control.

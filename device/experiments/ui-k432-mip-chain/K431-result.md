# K431 unplugged hardware result

The operator reported a freeze during the boot-logo-to-Lock-Screen
transition with both USB and charger disconnected. Safari was never
opened. VBUS reported disconnected at 8.111 s and the trace reports
no later known-state edge. The initial gauge samples also show
discharge. VBUS is polled rather than observed continuously.

The full SWEETLOG contains 2,754,226 payload bytes, 400 flushes and
no wrap. The complete stock boot_a readback was independently verified
after collection. All six isolated children ran and exited zero. All
eight Store/DontCare cases executed and all 16 defined Store consumer
checks matched. Native copy, surface isolation, live draw and live
blit passed. Both R32Float formats and all 12 required writer phases
passed, including exact `0x3f000000` coverage. The unsupported optional
RT2-only request was refused independently of the supported tests.
No K427-style SIGSEGV recurred in these isolated processes.

## First repeating output

Times are boot-relative. Each tag covers the sampled grid unless
identified as a full-buffer hash.

| Time | Observation |
|---|---|
| 70.310–72.086 s | Initial nearly white output, source tag `a27ae6c1`. Swaps continue while the last sampled sequence is 6. |
| 72.437 s | Last measured different SID 4 frame, swap 83 after group 1 sequence 7. The producer and XR source match at `63bd94c1`; converted and panel tags are both `a3a57505`. |
| 72.471 s | SID 1 first shows its final repeated full-buffer hash `295895de02fa39e6`. |
| 74.613–74.637 s | Commit `74302292` completes after the larger Lock Screen composition, group 1 sequence 32. Producer and swap 85 source match at `c9fa1035`; converted tag `c01adf27`, panel `4ec2b205`. The full SID 4 hash at 74.677 s is `8af03fdb196498be` and repeats later. |
| 75.322 s | Swap 88 for SID 1, sequence 75. Both producer and XR source match at `bab283f5`; converted and panel tags are `b79249f3`. |
| 78.242 s | Swap 89 joins commit `78185869`, SID 4 and sequence 78. The producer, pre-conversion source and pre/post cache witnesses match the earlier `c9fa1035`. |
| 215.153 s | Swap 1638, sequence 2154, displays the same sampled SID 1 content. The producer trace persists to 216.421 s. |

All 66 joined samples from 74.637 s onwards use those two per-SID
tuples. The stable frames therefore start at the completed XR
producer or earlier. This trace does not establish a particular
incorrect shader instruction, draw result, source layer or exact
visual freeze timestamp. The panel-memory hash measures memory, not
physical scanout.

## Rendering operations

The short changing SID 4 command buffer had six operations and no
inner submit. Commit `74302292` submitted 153 operations and 23 inner
batches with no buffer error or omitted operation reported for that
buffer. The new workload includes `variable_blur_downsample_frag_lph`
reading its own RGBA16Float texture resource during downsampling and
`glass_background_cr_lph` compositing back to the 1242×2688 XR target.
The recorded alias is resource-level; it does not prove simultaneous
read and write of the same mip. A full-screen BGRA IOSurface 286 was
also imported and received a separate fenced 61-op batch. Its scene
role and eventual drawable use remain unverified.

The traced follow-up commit `78185869` retains formats 552, 115 and
55 in RT0/1/2. The two display batches wrote back mask `07`;
the intervening 640×640 private pass wrote back `03`, and group
sequences 76–78 completed. Trace buffers use cached NIR, whose metadata
cannot be used to infer the absence of framebuffer fetch. No packed
BGR10_XR format or import refusal was reported. A 640×640 input and
two earlier RGBA16Float inputs have the all-zero *level-zero tile*
fingerprint `25e26bc5`. Prior traces never proved that those sparse
reads examined the mip actually written or sampled, or that selected
zero tiles should contain color.

The nonfatal `0x858` event follows the first repeating SID 4 sample.
There are successful command buffers and progressing swap waits long
after it. Some startup shader variants cost hundreds of milliseconds,
and a small omitted-draw count appeared during specialization, but
the later BackBoard counters report zero command-buffer errors at
1,500 buffers and 26,837 draws. SpringBoard dispatches main-thread
touches and system events through 210.167 s. The older trace does
not carry allocation-level lifetimes for every transient texture.

## Comparison

K430's charger-connected freeze had different pixel content but the
same two-surface repetition while fences advanced. K220, K222 and
K226 showed comparable repetition in ordinary Home and Settings use.
K429 had a longer visibly responsive phase; its pixel observer ended
before the reported late freeze. K205 and K207 remain working
references for earlier hardware UI behavior, with different stack
and ABI assumptions. K414 already showed stable full XR hashes and
K419's scoped cache observation did not change them. K424 fixed the
separate CPU coherency regression. K425 through K428 isolated
coverage and resource issues; K429 verified the RT2 correction with
exact values and restored usable UI on that run. K431 reproduces a
remaining upstream freeze with charging, Safari and extended use
absent. The richer compositor workload is a lead and the reason for
the scoped mip-chain experiment.

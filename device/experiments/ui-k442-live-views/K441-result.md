# K441 hardware result

The independently verified capture is 4,198,400 bytes, SHA-256
`14cf7fed7d4671f903d98954dd9d25d6bb48a111d06a0ff0f73feb0d3b4500dd`.
It contains a valid v1 SWEETLOG header, 4,194,304-byte ring, 3,518,019
cumulative bytes, 427 flushes and zero overwritten bytes.
All fixed rows, including the production table-7 marker, validated.

All 19 children reached ordinary exit zero, with no timeout or spawn
failure. Each of the eight slot/clamp/mip-mode matrix combinations
returned `3400/3400/3400` and zero mismatches across 1,024 lanes.
Raw oracles agree with the retained matrix. The original unassisted
integer fetch matched levels 0, 1 and 2 (mask 7). The unassisted chain
matched distinct and same-resource cases, both split and batched
(mask f). The five centered/fractional LOD oracles all matched each
of their 1,024 lanes. Native BGRA/XR copy, Store, RT2 BGRA and RT2 XR
passed. The allocator reported 22 creates, 21 destroys, 0 retired,
36 tail pages and 573 recycled pages. No allocation-failure row was
populated.

This is hardware validation of the isolated samplerless integer
TEX_FETCH correction. Preserve the dedicated Valhall table 7.

## Normal UI

The owner reported unchanged, stale, flickering Lock Screen output.
Raw records contain 579 SBIconScrollView lines and include gesture
offsets 414.00, 404.67 and 131.67. That demonstrates delivered scroll
activity while the physical image remains stale.

All 58 sustain records report graphics 1 and late 0. Of these, 56
join to unique successful waits and source witnesses. The recurring
tuples are as follows.

| SID | Converted | CPU-mapped framebuffer | Samples |
|---:|---|---|---:|
| 1 | 845c3305 | 845c3305 | 21 |
| 3 | 48aa37bc | 29e3ef8c | 26 |

Twenty-five of the latter join with the XR tag 03938f45, while the
21 samples from SID 1 join with XR tag f3221845. Sampled fingerprints
are sensitive to format, geometry and placement. They do not
identify the image shown on the glass or its physical DMA address.
The capture establishes neither exact luminance nor the first
incorrect touch-driven pixel. K440's calibrated physical BGRA
presentation remains a valid comparison.

The raw log contains 25 variable-blur downsample records with
wrapper-level own-target hints, six clamp-downsample, eight
downsample and 49 glass-background operations. Destination RT
level records include 0–4. The hints are not sampled-level
witnesses. In the archived private QuartzCore translation, ordinary
variable blur has 13 FP16 explicit filtered samples through texture
index 3 and inline sampler index 1, with a runtime LOD from UBO 1
offset 0. The clamp version has 13 implicit filtered samples.
The private AIR metadata labels the source-level field in a
32-byte constant buffer and also records a distinct half constant.
No runtime source-level value or subresource overlap is established
by these static instructions. The exact live shader inputs and
pixels remain open. The user confirmed stock restoration.

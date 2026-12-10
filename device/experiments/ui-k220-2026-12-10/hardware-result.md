# k220 hardware result: Home freeze reproduced without search

The operator reported the picture froze on Home immediately, with no
Spotlight interaction, and returned to Android. Android reported a new
boot ID, boot_a matched the k220 digest, and the new full ring was read
without writing to the device. The ring did not wrap: 2,843,345 bytes,
42,902 lines, 487 flushes; it begins at kernel boot and ends at about
400 s monotonic. The raw log remains local, untracked.

## Observations

- SpringBoard's startup queue recovered at 74.686 s (45 missed checks).
  It answered after unlock with zero missed checks at about 106.39 s.
  No Spotlight process marker or Spotlight abort was present. Separate
  recurring aborts were seen in suggestd (17, first sampled stack in
  SGExtractionScannerWrapper init) and SafariBookmarksS (15, first
  sampled stack resolving the MobileSafari container path). Their
  existence is not evidence they caused the Home freeze.
- All 3,127 swap IDs have a paired fingerprint record. One submit
  line and one completion line did not parse, but the two affected
  IDs each have their fingerprint and both fence records. There were
  3,046 parseable Metal completion markers. The GPU's 0x858 was
  explicitly nonfatal, near 121.54 s, with swaps continuing afterwards.
- The two final incoming RGB tags first alternated at 109.24 s.
  The source still showed other values around 117.25–121.24 s; **from
  frame 264 at 121.343 s through frame 3127 at 399.944 s, all 2,864
  consecutive frames carried just two incoming tags**, one tied to
  original surface 1 and the other to surface 3. Both used the same
  scratch BGRA surface 4 after XR10 conversion. This is a repeating pair,
  not continuous production of new UI content and not one identical
  framebuffer tag across all swaps.
- Between 183 and 193 s, 249/249 posted events matched an input
  bridge send, with maximum post-to-send under 8 ms. Across 150 frames
  in that window, each original surface's incoming tag and corresponding
  framebuffer tag stayed unchanged. From 130 s to the end, 2,756 of
  2,766 frames used the two usual input/framebuffer pairs; ten output
  fingerprints differed without a new input fingerprint. Brightness
  scale stayed 256. The log does not mark the operator's exact first
  freeze; these windows are trace evidence, not an inferred UI timestamp.

## Interpretation and next discriminator

The no-search reproduction rules out Spotlight being necessary. Touch
reaches the input bridge and swaps/Metal completions keep running, but
both incoming sampled images are already repeating at the point just
before drawLayer. This shifts priority ahead of that copy/composite step;
it does not prove the panel works, that the application receives each
touch, or whether XR10 conversion, visibility/cache synchronization,
surface selection, or upstream rendering is the first stale point.
Driver stale counters reported zero in 61 summaries; surface-generation
zero cannot prove freshness. Compare each original XR10 surface before
conversion with the converted pixels, and correlate the actual rendered
target and GPU fence for that same buffer before trying a fix. Keep
Spotlight resources as a separate test.

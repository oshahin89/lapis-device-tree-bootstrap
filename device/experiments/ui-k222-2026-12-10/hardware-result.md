# k222 hardware result: named render targets match the stale display surfaces

The operator reported returning to Android, without a description of
the final screen or exact symptom in this run. Android had a new boot
ID and boot_a read-back matched k222. The complete unwrapped SweetLog
has 1,804,213 bytes, 24,197 lines and 431 flushes, from kernel boot to
about 278.7 s monotonic. No device writes occurred during collection.

## Integrated trace

- 541 swap submits and completions parsed; 540 swaps had paired
  fingerprints (ID 351 missing). Of 537 valid XR10 samples, 536
  matched the expected conversion; the single mismatch, frame 319 at
  142.822 s, did not persist. The long constant interval had no
  conversion mismatches. One brief mismatch could reflect a source
  changing between the two reads; it does not diagnose conversion.
- 457 Metal records, all with fences and reported success; none had a
  truncated target list or lacked a nonzero named IOSurface. The
  corresponding primary display targets were surfaces 1 and 4.
  432 frames had a successfully completed fenced batch naming the
  same surface ID in the 250 ms before swap-ready. This is a candidate
  correspondence, not exact producer/frame linkage.
- Earlier UI content did change (multiple distinct per-surface
  fingerprints after software unlock). In the later interval,
  **all 85 sampled frames from 151.979 to 274.896 s had one raw XR10
  fingerprint shared by both surfaces**. The post-conversion RGB
  was also one value; the framebuffer retained a fixed, different
  tag per surface. Dimming stayed unchanged.
- Within that interval, 86 fenced Metal batches completed, 76 with
  internal submissions in addition to the final-flush path. 73 of
  the 85 sampled frames had a recent completed batch with the same
  surface ID and no copied fallback storage flag. At 169–171 s,
  all 89 posted touch events were read/sent by the bridge; only
  two swaps completed in that window, both with the unchanged source
  image and a same-ID completed batch. This is not evidence of
  continuous presentation: there were ~57 s and ~37 s gaps between
  later samples. After the logged power-key event, another 36 frames
  still had the same per-surface fingerprints.
- SpringBoard's startup queue recovered at 72.198 s and answered
  with zero missed checks after the unlock notification around
  125.61 s. The familiar GPU 0x858 event was labelled nonfatal and
  followed the first flat sample in this longer interval. Nothing
  here establishes a full system hang.

## Next discriminator

The simple hypothesis that Metal names entirely different IOSurface
IDs from the ones the framebuffer samples is weakened. Matching
IDs and successful fences do **not** prove that the GPU wrote fresh
pixels through the exact same backing pages or that new pixels were
visible to the CPU. Compare the submitted target's backing storage
and store/export path with the display mapping; distinguish reused
content, missing write-back, and stale CPU visibility before changing
conversion, panel, shader or Spotlight settings. Keep k222 available
for a repeat and correlate the user's last visible screen with the
late time window before asserting the visual onset.

# K422 hardware result (2026-12-17)

The operator waited three minutes for first-boot shader compilation. The Lock
Screen still repeated, sometimes flickering black, with an empty lower-right
shortcut and a missing battery icon. No visible Home transition. Collected the
entire 4,198,400-byte SWEETLOG ring: unwrapped, 538 flushes, 2,933,066 payload
bytes and 30,550 lines. Restored stock boot_a and verified independent readback
`93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`.

- Cache isolation was active. K421 had 650 logged disk hits and zero builds;
  K422 began with zero hits and a fresh compile, and reached 286 hits, 264 new
  stages and 263 saved. The log says no globally complete shader set exists;
  these numbers and three successful bounded waits establish the relevant
  compile path ran and warm hits occurred. The defect persisted afterward.
- Backboardd reported 1,500 command buffers/116,838 draws in the latest
  cumulative sample, no command-buffer errors. Its ten printed asynchronous
  specialization reports do acknowledge up to ten omitted draws, not ruled
  out by the separate command-buffer counter. This does not explain hundreds
  of identical later frames by itself. K410 already made bounded XR waits
  broadly successful without restoring the display.
- Both 26,836,992-byte CPU-view full hashes settled and repeated: SID 1
  `4edb5b9bb94f1a7f` (26 records, 78.77–383.69 s); SID 3
  `b7afc834c22767b6` (14 records, 111.95–384.68 s). As in K419/K421,
  the settled frame-center conversion was repeatedly the same flat
  `#374931`. All 13 eligible cache-invalidation pairs agreed. Completion of
  CB 111766352 and swap 110 agree at SID 1, tag `8e4946f2`, group 1
  seq 147, with the final submission accepted and the swap wait successful.
  The stale-looking output exists before XR conversion. This is not an
  independently validated GPU byte sample. XR presentation cannot alone
  account for uniform incoming bytes.
- K422's periodic records did not sample a black transition after startup.
  K421 sampled a black source XR frame in early startup. K422's 39 swap
  summaries recorded no displayed swaps before GPU work, and no timeout
  drops were logged. These are not a continuous panel capture: neither a
  black incoming frame nor panel scanout can be ruled out for the operator's
  observed flicker. The missing glyphs are not demonstrated to share a cause.
- The standalone GPU content test failed (exit 1): four defined Store cases
  had stale CPU reads after surface reuse, and every scoped invalidation and
  independent full-size copy matched expected pixels. This is reproducible
  even without stale shader cache, distinct from what has been proven about
  the live compositor. Invalid K420/K421 partial-copy results remain excluded.

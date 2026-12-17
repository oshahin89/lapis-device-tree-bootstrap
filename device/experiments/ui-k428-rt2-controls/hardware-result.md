# K428 hardware result (2026-12-17)

The operator observed an entirely black display for the eight-minute
test; no visible Lock Screen, icons, or transitions. The entire
4,198,400-byte SWEETLOG extraction is local (617 flushes, no wrap,
3,479,753 payload bytes, 36,334 decoded lines). Stock boot_a was restored
and independently read back against SHA-256
93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90.

## Six isolated processes

One start and one normal exit for every row; **zero signals, wait
errors, or timeouts** across all six. A normal exit is not a pixel pass.

| Process | Exit | Checkpoints and pixels |
|---|---:|---|
| native-control | 0 | BGRA8 and XR10 both set up; known nonzero GPU-produced images blitted to independent IOSurfaces. All four phase/format first-read comparisons matched, plus both untouched-surface preservation checks. |
| rt2-bgra | 1 | Setup OK. Phase 0 independent-mask FAIL and same-pass-fetch FAIL. Pixel (0,0), channel 0: actual 0, expected 0x80 on first read and after the existing scoped reread. Phase 1 deliberately not run after failure. |
| rt2-xr | 1 | Setup OK. Phase 0 independent-mask FAIL and same-pass-fetch FAIL. Pixel (0,0), channel 0: actual 0, expected 0x2020 on first read and after scoped reread. Phase 1 not run. |
| store-only | 0 | All 16 defined first-read consumer checks matched. Undefined DontCare outcomes are not regressions. |
| live-draw | 0 | 256-byte stride, 64-byte minimum; mapping/input/pipeline succeeded. Both phases reached encode, CPU write, GPU completion and readback. Both initial nonzero and late CPU write matched. |
| live-blit | 0 | Same setup and both phases reached readback. Both initial nonzero and late CPU write matched. |

The K427 SIGSEGV did **not** reproduce in the isolated K428 runs. K427
warm and cold did crash after the old Store matrix in the same process,
after a BGRA pipeline link line but before the first live-draw result.
There is no faulting userspace PC. Process history, order, or resource
lifetime remains a discriminating hypothesis; a passing isolated draw
does not prove the previous crash fixed or identify its instruction.
K428's full suite is not passing because both RT2 subprocesses failed.

## RT2 and live display

- The fixture requests zero clear, then an R32Float 0.5 write in one
  quadrant, then a same-pass color-2 fetch. The following separate
  command buffer samples the stored mask into a separate BGRA8 IOSurface
  and validates its red lane. Failure is present in both read routes,
  not just XR conversion. The independent-mask lane check is boolean:
  it did not log the first raw R32Float value or even the first red
  mismatch. Do not claim the mask was entirely zero, or locates a fault
  precisely at store, fetch, or sampling. A writer-only and a known
  nonzero clear/upload witness are still needed.
- Test pass actual trace: attachment bits 05, clear 05 on op 0, op 1
  fetch mask 04, batch writeback 05, same RT2 resource across both ops.
  BGRA commit 87581720 and XR commit 87872654 each reach group 2 sequence 2
  in separate contexts. The independent sampling outputs both recorded
  sparse tag 845c3305 and the test rejected both. No trace of correct
  intermediate 0.5 exists. RT1 is absent in this fixture, unlike the
  full three-attachment live CoreAnimation pass; test the hole in isolation.
- iOS and SpringBoard launched, BackBoard drove GPU work, and XR-to-BGRA
  conversion ran beyond 4,500 frames. Six UIKit Home-window hit records;
  other captures already established icon-list/dock hits. No captured
  SpringBoard/BackBoard signal exit or watchdog. 4,461 parsed successful
  command-buffer completions, no omissions or failures in those records.
  The early AS2 startup fault and later 0x858 nonfatal event match the
  repeated signature on preceding boots. Three logged specialization
  waits ready, zero timeout; no identified GPU shader compile failure.
  Restored warm state generation 375 loaded; late NIR counter
  591 disk hits, 9 compiled, 9 saved. Do not reopen cold-cache trials.
- First confirmed **live** bad content is the produced XR IOSurface
  before conversion/physical scanout. During a linked sample, commit
  143646035, group 1 seq 349, SID 4 and swap 119 match tag f3221845.
  Thirteen stable same-frame CPU cache pairs were equal. Later XR center
  ffff004e00660054 maps to black, and converted samples frequently have
  0 or 73 nonblack of 13,104 with black center. DCS command range
  642–1346 is not measured panel luminance; it cannot create near-zero
  XR source values. Distinguish this from K425 cold, where driver
  brightness reached 3541 yet sampled image was nearly black.
- K428 warm fetch counters on selected live ops may say 00 because
  persisted NIR reload omits a separate trace-only metadata field.
  K425/K427 cold independently proved active RT2 fetch on actual
  compositor operations. Old K420/K421 private zero-copy witnesses
  remain invalid because their own positive calibration failed.

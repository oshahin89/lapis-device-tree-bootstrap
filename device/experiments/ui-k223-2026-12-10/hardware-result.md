# k223 hardware result: presenting stopped on the return from Settings

Operator: unlocked, swiped across Home pages, opened and scrolled
Settings, connected Wi-Fi, opened/dismissed Notification Center and
returned to Settings successfully. The picture froze when swiping back
to Home. Returned to Android with a new boot ID; boot_a still matched
k223. The full unwrapped log runs from boot through ~356.119 s
monotonic: 2,534,842 bytes, 35,175 lines, 485 flushes. Capture was
read-only and the private raw ring remains untracked.

## What the two measurements found

- 50 scratch reads completed successfully and each copy window observed
  one submission. Using the same IOSurface's samples within 250 ms on
  either side, 13 had stable brackets and all 13 matched, 13 had changing
  brackets and 24 lacked a bracket. No stable bracket showed a
  GPU/display discrepancy. The last probe was at 232.936 s, before
  presentation stopped; the post-freeze interval does not have a valid
  scratch comparison. In the instrumented full run there were also 53
  expected-vs-converted fingerprint mismatches out of 1,227 valid XR10
  samples. Those are separate from scratch comparisons; pre/post reads
  can see a moving source and do not identify the cause on their own.

## Boundary around the symptom

- 1,233 display completions and 1,230 paired fingerprint records.
  The last display completion was frame 1233, at 233.131 s.
  The last completed Metal batch was at 233.088 s. The previous frames
  show multiple changing source tags. **No further frame completions
  for the remaining ~123 seconds.** In this run the main symptom is
  cessation of frame completion, not only repeated output as in k222.
  The exact physical onset is not time-marked.
- After the last frame, 82 touch posts were seen and 81 were read/sent
  by the input bridge (three bursts of 30, 28 and 23 matching events, plus
  the single near-power-event post). The GPU address-space error
  0x4c002c3 was logged around 236.845 s, roughly 3.7 s after the
  last display completion. It is distinct from the intentional GPU
  startup self-test fault and was not present in the k220–k222 captures
  checked. It therefore cannot by timestamp alone establish what stopped
  the very first frame.
- Metal progress went from 1132/1132 at ~236.626 s to 1133 commits /
  1132 completions and remained there in the 240.641 s and 247.668 s
  samples. Backboardd main thread remained in its message loop.
  The render-side thread was in a DRM sync-object timeline wait inside
  Panfrost CSF submit, then inside context reinitialization/cleanup
  while still waiting on a sync object. A texture creation thread
  subsequently waited on Gallium's context lock. No subsequent recovery
  of presentation was captured before the power event and Android return.

## Follow-up

The strongest next target for this reproduction is the GPU fault-to-
recovery path: match the outstanding render submission to its timeline
point and why cleanup failed to unblock rendering. Do not call this a
cache-sync diagnosis or a fix for all prior manifestations. Because k223
adds copy jobs, first compare the same Settings → Home path on existing
k222 if a control is needed; an absence/presence comparison across one run
is not enough to blame or clear instrumentation.

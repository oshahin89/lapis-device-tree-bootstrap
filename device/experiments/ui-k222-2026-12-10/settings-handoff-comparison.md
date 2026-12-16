# Settings handoff: two k222 failures against the k223 working entry

Alignment: boot-monotonic display fingerprints and Metal completion
records. Preference process-monitor and SpringBoard appearance messages
do not themselves carry boot-monotonic time; they are bounded by nearby
trace lines in log order. Asynchronous writes make these approximate
bounds, not exact times of taps or scene transactions.

| Run | First frame with common transition fingerprint | Time bracket of Preferences monitor / SpringBoard warning | First fenced batch naming nearby imported BGRA surface | What the display did |
| --- | ---: | ---: | ---: | --- |
| k222 first | 151.979 s | ~152.024–152.346 s | 152.528 s | 85 samples with the same raw tag through 274.896 s |
| k222 repeat | 117.013 s | ~117.060–117.960 s | 118.209 s | 120 same-tag samples through 178.605 s, two different samples, then 102 of the original tag through 196.514 s |
| k223 | 126.728 s | ~126.760–127.749 s | 127.942 s | Three same-tag samples, then new fingerprint at 130.172 s, followed by visibly working Settings per operator |

## What this changes

- In the repeat run, the final 13-second stretch was not the earliest
  stale interval. The first stretch persisted for ~61.6 s with 150 of
  152 input posts matched to bridge sends and 121 successful fenced
  Metal batches. For 105 of the 120 stable fingerprints, a preceding
  fenced batch named the same final surface within 250 ms. This is
  still temporal association, not proof of pixel stores.
- k223 is a positive comparison for opening Settings before its later
  return-to-Home fault. The same warning, the same transient XR10
  fingerprint, a newly imported 1242×2688 BGRA surface, and a fenced
  batch listing it as a draw target are present in all three entries.
  Neither the warning nor the one transient fingerprint is sufficient
  evidence of the freeze. Its persistence distinguishes k222.
- Settings' process is present in the failing captures. However, the
  BGRA surface is shared between SpringBoard and backboardd and has no
  app/scene provenance in these records. A target declaration plus a
  fence does not prove a particular Settings buffer was written or
  sampled. The final XR10 compositor surface should not be expected to
  have the same ID as the app/transition BGRA surface.

## Next useful boundary

Record scene-producer surface ID and generation, the actual fragment
texture binding in the display-target draw, and whether the backend
emits or omits that draw and stores the target. Keep the existing frame
and touch trace. Use bounded metadata records, not extra GPU readbacks:
a new buffer never bound points toward scene/compositor handoff; a
fresh one bound and the output staying stale points toward draw/store
or visibility. These branches also require confirming buffer freshness
rather than assuming an ID change proves that its contents changed.
No build, phone access or flash needed for this comparison.

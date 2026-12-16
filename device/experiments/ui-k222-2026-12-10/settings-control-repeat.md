# k222 repeat: stale content on opening Settings without k223 copy probes

Operator reached Home, swiped several times in both directions, and
reported the picture froze on opening Settings. The phone returned to
Android with a changed boot ID and verified k222 still in boot_a.
This repeats the previous k222 symptom, not the planned k223
Settings → Wi-Fi → notifications → Home route: Settings was not
visibly reached, and the gesture is not independently time-marked.

The fresh, unwrapped ring spans boot through 200.419 s, with
1,943,595 bytes, 26,390 lines and 379 flushes. It was read only.
Across the run: 883 display completions, 880 fully paired fingerprints,
776 fenced Metal batch records with zero reported failures and 320
matched input sends of 325 logged posts.

- From frame 780 at 183.460 s to frame 883 at 196.514 s, all 102
  parsable frame fingerprints matched one raw XR10 tag, one converted
  tag and one framebuffer tag. Surfaces alternated (51 samples each).
  The immediately preceding two parsable frames had different raw tags.
  Selected sample regions are not a full-panel comparison; the operator
  independently observed the same stuck picture.
- In that tail there were 74 successful fenced Metal batches; 92 of
  those 102 frames had a completed same-surface candidate in the 250 ms
  before ready, not proof of which draw reached the sampled pixels.
  The sole touch post in that window did not pair with an input-send
  record; do not infer general touch failure from that one post.
- After the last frame the ring continued for about 3.9 s. The last
  progress snapshot around 199.918 s reports 776 commits / 776
  completions, not an outstanding batch. No timeline wait or cleanup
  stack of the k223 type appears in the saved tail. The ring includes
  the intentional startup AS self-test and an earlier nonfatal CS
  event; the distinct runtime AS fault of k223 is absent in this capture.

The observable freeze can occur without k223's extra GPU copy and
without the matching fault/recovery signature. This does not determine
whether that signature would occur on k222 after the same full return
from Settings. The repeated k222 symptom points upstream of the
conversion in the sampled area; distinguish scene updates from render
pass/draw execution against the display surface. Treat the k223
recovery bug documented in 41ca235 as a separate repair, not a fix for
this reproduction. No further flash or restart during analysis.

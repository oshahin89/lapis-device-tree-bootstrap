# k226 hardware: Home freeze, no Settings transition in this run

Operator unlocked and reached Home, then the picture froze before
any Home swipe. The battery percentage text was visible, but the
battery icon outline and fill were absent. The operator clarified that
this partial rendering is recurrent across earlier builds, not new
in k226. Preserve it as a separate reproducible visual symptom; the
point at which it first appeared is not established. Returned to
Android; boot ID and SWEETLOG header changed and boot_a verified k226.

Read-only unwrapped capture: 1,626,369 bytes, 21,371 lines and 405
flushes, with trace activity through 245.752 s. There are 452
display completions. The final 325 sampled frames, 100.553–241.961 s
(~141.41 s), have one original-layer fingerprint across both rotating
display surfaces. The sampled framebuffer tuple changed once on one
surface; the original-layer fingerprint did not. In that window there
were 280 successful fenced Metal batches and 79 of 80 touch posts
matched by the bridge (not necessarily actions before onset).
All 325 expected-vs-converted samples match. Latest sampled counters
were 332 commits / 332 completions. The GPU recorded the startup
self-test and a later nonfatal CS event with field 0x858, not k223's
runtime fatal AS/recovery stall signature.

The new bounded wait executed once, in the earlier 68.795 s batch
(~199.249 ms, two pending lookups ready, zero timeouts). There is no
Settings process-monitor marker or producer/consumer content pair
in this run. We exercised the wait at startup, not on the intended
opening-Settings path. Therefore don't conclude that the wait
rescued, worsened, or failed to rescue that transition. Only one
run on this image and no time-marked observation of exact Home onset.

The raw and converted fingerprints are sparse full-frame grids, not
a battery-outline/fill region measurement. The trace cannot attribute
the missing artwork to a particular draw, texture, mask, or clip
path. The battery service reports a percentage and display can render
its number, but the remaining artwork and the freeze should be
tracked separately until there is evidence linking them. Use the
always-reported Home status-bar artifact as a test target before
requiring Settings to open again. No additional flash or reboot.

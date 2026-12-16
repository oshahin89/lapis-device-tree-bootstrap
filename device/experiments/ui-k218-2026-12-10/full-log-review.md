# k218 full-ring review

Scanned the complete chronological SWEETLOG ring: 33,063 lines and
2,248,161 bytes. Correlated touch-post, display-submission/display-done,
GPU, and process events before and after unlock. No kernel panic or
later SpringBoard main-queue stall marker was found.

- Around Spotlight launch (line 17345), the graphics trace had one
  command batch with 508.0 ms from creation to commit and another
  with 397.7 ms from commit to recorded completion (17350, 17244).
  These are pipeline intervals, not direct GPU execution time. Frames
  continued through and after this interval; the first complete frame
  after the Spotlight banner completed about 25 ms after ready.
- After unlock, for 1,002 intact frame records the median ready-to-done
  was 22.64 ms and the maximum was 38.32 ms. The missing complete line
  for frame 440 is visibly interleaved with another printk (16714);
  its two display fence records and later frame 441 remain logged.
- The five later display-submission gaps over 10 seconds had no touch
  posts (tl: p) inside them. The 60-second gap had 961 Metal commits
  and 961 completions at its first snapshot (28196). These gaps show
  no new display requests, not an identified freeze under touch.
- The runtime 0x858 event was nonfatal (22705). Frame 864 was submitted
  and completed immediately afterward; display continued to frame
  1133 and touch posts continued. The boot fault at 309 was from the
  deliberate negative self-test, which recovered.
- SafariBookmarksSyncAgent aborted near Spotlight startup and again
  later; some background services also failed. cameracaptured produced
  a host_statistics64 count warning already during startup. Neither
  observation identifies a cause of the Home freeze from this capture.

The capture does not mark the exact moment Spotlight dismissed. The
strongest next comparison is the same Home swipe immediately before
opening Spotlight and after dismissal, logging the transition, touch
routing and first new frame in one time base. Do not treat the
startup wait or transient rendering delays as proof of the Home freeze.

# k221 hardware result: visible Lock Screen froze before XR10 conversion

The operator saw the Lock Screen remain unchanged through touch attempts,
waited about two minutes, then returned to Android. The boot ID changed
and boot_a read-back still matched k221. The full unwrapped ring contains
1,475,673 bytes, 19,342 lines and 416 flushes, from kernel boot to about
249 s monotonic. The capture is private and untracked. Reading it made no
phone writes.

## Timeline and evidence

- SpringBoard's startup queue recovered at 72.692 s after 45 missed
  checks. The log later recorded lock state 0 at about 124.32 s and the
  main queue answered with zero missed checks after that notification.
  This is an internal state change, not evidence that the physical
  Lock Screen picture updated or that any particular swipe unlocked it.
- Four deliberate-looking gesture bursts from 122.984 to 144.857 s
  carried 44, 51, 22 and 47 posted events. All 164 matched input-bridge
  read/send records (largest post-to-send 13.113 ms). The final burst
  completed in the bridge in at most 0.271 ms per event, without a swap
  during the burst or the next second. The next sampled frame at
  148.723 s still had the same content.
- Across the whole ring, 215 submits and 215 completion records parsed.
  There were 214 paired fingerprint records (ID 32 missing), of which
  211 contained valid XR10 samples. **Expected and actual converted RGB
  matched in all 211.** From frame 104 (89.708 s) to the last frame
  215 (245.601 s), all 112 recorded frames had the same raw XR10,
  expected RGB, actual converted RGB and framebuffer tags, even as
  original surface IDs 1 and 4 alternated. Unlike k220's two-content
  pattern, these two surfaces converged to one sampled image. The period
  covers the touch bursts and reported wait, but the exact moment
  the physical screen stopped changing was not marked.
- Presentation was intermittent, not continuously active: there was a
  60 s gap after frame 164 and another ~34 s gap before frame 166.
  The final submissions after the observed power-key event still had the
  same sampled content. GPU event 0x858 at about 111.47 s was labelled
  nonfatal, follows the start of the unchanged content, and is followed
  by more completions. No unsupported inference about a GPU reset or a
  continuous stall is made.

## Interpretation

This failure is visible on Lock Screen as well as Home. The kernel and
input bridge stayed responsive, while the sampled image was stale
**before** XR10-to-BGRA conversion; that conversion matches the expected
sampled pixels. This does not establish whether upstream rendering reused
old content, selected the wrong surface, or produced new bits not visible
through the CPU mapping. Sparse fingerprints do not certify every pixel,
the physical panel, or delivery to the target application. The next
test should identify which backing buffer the compositor submits as the
render target and correlate its completion/fence with the exact surface
the framebuffer samples, without changing shaders or Spotlight assets.

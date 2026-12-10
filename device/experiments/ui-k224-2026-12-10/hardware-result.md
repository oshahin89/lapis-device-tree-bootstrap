# k224 hardware: Settings entry reproduced stale frames

The operator unlocked, swiped on Home, and observed a freeze on
opening Settings, then returned to Android. The capture had a changed
Android boot ID, a new SWEETLOG header and verified k224 in boot_a.
The unwrapped log, read only, has 24,916 lines, 1,900,819 bytes and
406 flushes, with trace activity through 226.044 s. The raw ring is
private and untracked.

- There were 787 display completions. Frames 644 to 787 (144 paired
  samples) have the same raw XR fingerprint from 138.484 to 222.341 s,
  alternating between two final display surfaces (72 each); packed
  and sampled framebuffer content are also constant, and all 144
  conversions agree with their expected sampled output. 127 of 128
  touch posts matched bridge sends in the same tail. 142 fenced Metal
  batches reported success; 128 of the 144 frames had a nearby
  same-target fenced batch, which is not a proof of producer identity.
- The new handoff log has 700 parsable backboardd batches, all fenced
  successfully. No Preferences or SpringBoard H rows were captured,
  and the backboardd cap was not reached. A newly imported app-sized
  BGRA candidate appears alongside Settings process monitoring and
  the SpringBoard opening transition. In that candidate's initial
  batch (~138.978 s), 27 large-target draws were accepted and 84
  were omitted by the shader-variant branch. The metadata pair buffer
  overflowed, but the separately maintained per-batch counters did not.
- Around 140.476 s the candidate was offered as a fragment texture
  to an accepted draw targeting one of the display surfaces; its
  containing batch fenced successfully, reported no omissions and
  did not request discard. The same-target frame at 140.498 s still
  had the frozen fingerprint. This is the only captured source edge
  with that ID. It rules out claiming that this candidate never
  entered the final draw's inputs. It does not prove candidate
  ownership, fresh source pixels, actual shader sampling, or store.
  Later source ID zero can mean an untracked intermediate texture,
  not the absence of a texture.
- No repeat of the k223 fatal runtime address-space error/recovery
  stall. A nonfatal CS event with fault field 0x858 appears around the
  opening transition in both k224 and the repeated k222 failure, and
  not in the k223 single run that visibly reached Settings. The first
  frozen fingerprint precedes that record in k224; this association
  is a lead to investigate, not a diagnosis. Last watchdog snapshot
  reported 700 commits and 700 completions.

Next: inspect the existing shader variant and CS event paths around that
batch and determine whether the input candidate was rendered with usable
content. An accepted downstream draw and fence are not enough to declare
the upstream picture valid. No new flash or reboot during analysis.

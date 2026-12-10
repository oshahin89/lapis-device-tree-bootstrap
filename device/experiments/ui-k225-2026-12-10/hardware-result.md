# k225 hardware: nonuniform transition input, stale displayed output

Operator repeated the Home swipes and reported freezing when opening
Settings, then returned to Android. Read-only capture verified a
different Android boot ID, a new SWEETLOG header and k225 in boot_a.
The ring did not wrap: 1,820,728 bytes, 23,574 lines, 398 flushes,
with trace activity through 206.209 s. Raw ring remains untracked.

- The final 74 paired frame samples, 125.284 to 202.418 s (~77.13 s),
  have one raw XR fingerprint and matching expected/converted samples.
  Each final surface accounts for 37 samples. There were 74 fenced
  Metal completions without reported failure in this window and 18 of
  19 touch posts matched bridge sends. Last watchdog snapshot showed
  582 commits/582 completions. No repeat of k223's fatal runtime
  address-space fault and stuck recovery stack.
- Four content records passed the local seed and repeat-read criteria:
  three producer samples and one consumer sample. One producer/consumer
  pair refers to the same app-sized direct BGRA transition candidate
  imported by backboardd near Settings entry. Its first batch
  (126.674–126.833 s) targeted it and recorded 27 accepted large-target
  draws and 85 shader-variant omissions. The eight-entry relation list
  overflowed; the operation counters are independent.
- After that producer fence, at ~126.833 s, all 64 sampled pixels had
  nonzero RGB and 34 differed from the first pixel (including alpha).
  At ~128.234 s, after a successfully fenced accepted draw in which
  the surface was offered in a fragment slot of a final-display
  target, the same grid, variability, and seed were observed.
  The producer reading ended ~1.388 s before consumer commit. The
  candidate was not a blank or uniform image in the observed
  CPU mapping. A same-target display sample ~24 ms later still
  had the stale fingerprint, which began before the pair.
- The nonfatal CS event with field 0x858 recurred between the paired
  readings and was also in the k222 repeat and k224. It comes after
  the first stale fingerprint here and its association isn't proof of
  causality. Two GPU buffer handles for the same shared surface, with
  matching layouts, also occurred in the prior successful k223
  Settings entry; the handle difference alone is not diagnostic.

The paired observations narrow the problem but do not prove the
intermediate surface is the complete Settings scene, nor what pixels
the GPU actually sampled. The consumer reading was made after its
fence; a stable CPU alias is not proof of visibility inside the GPU.
No same-probe successful Settings entry is available as a control.
The 85 skipped operations are a concrete upstream difference to
investigate, not proof that they caused this freeze. No more flash
or reboot during analysis.

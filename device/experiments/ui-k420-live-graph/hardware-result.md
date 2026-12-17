# K420 hardware: treat the unexpected all-zero GPU-copy signature as uncalibrated

User saw the same frozen Lock Screen after unlock and Home swipes. UIKit
hit-testing reached Home icons and Dock. Android returned; boot_a was
restored from the verified stock backup with independent readback SHA.
Preserved full ring and header (2,392,945 bytes used, 25,799 lines,
429 flushes, not wrapped). No new persistent device modifications.

All 12 same-swap kernel CPU pinpoints matched across scoped maintenance;
the two XR SIDs settled at stable but different grids. Same kernel
alias result as K419 (14 equal). K414 recorded stable whole-surface CPU
hashes. K416-reuse and K418 continue to show an isolated CPU visibility
failure with scoped invalidate and GPU-copy recovery; K420 saw three such
defined reuse failures and exit 1, not a pass.

Two K420 live graph probes ran, both group-independent GPU-copy
submissions were recorded, fences returned 0, and 9/9 tiles copied by
reported API status for each source. Both reported 684a07c5 (the
32-bit FNV-1a of exactly 1152 zero bytes) on the XR target and on both
different intermediate formats, while the public CPU alias packed
identical coordinates to d8e92cc5. These are different hashes measuring
the same points, but no positive control ran for the exact multi-region
scratch copy. Do not conclude actual XR GPU data was zero, that IOSurface
ownership was faulty, or that the intermediate was black. A completed
submission and successful CPU map cannot distinguish unwritten/stale
scratch contents from the intended copied pixels.

- CB 105012203, final SID 4; source slot 3 at consumer op 115. Producer
  op 82 wrote a 256x320 XR target (fmt 552, mip 0), followed by batch 4
  group 1 seq 387; final traced batch was seq 388. Swap 132 is SID 1
  and not a same-surface pair. Swap 133 is SID 4 with matching original
  12x12 XR tag, but no matching wait ID was logged.
- CB 118689592, final SID 4; source slot 4 at consumer op 99, producer
  op 98 attachment 0 was a 1088x704 private RGBA16F target, mip 0.
  The op requested DontCare only for auxiliary attachment 1, not the
  primary color. Its surrounding batches (seq 424/425) are not proof
  of sampled-content correctness. Final seq 428 matched swap 139's
  wait; the ordinary output and presenter tags agree at fddc1c5d.
  Both were measured before conversion. Missing physical display
  movement is not attributable to XR conversion by this evidence.

Next necessary distinction: calibrate the same multi-region copy and
readback (dimensions, format, coordinates) using a nonzero known
pattern; only interpret live results after it passes. Do not change
the normal display cache policy based on an uncalibrated digest.

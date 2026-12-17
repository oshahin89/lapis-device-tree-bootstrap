# K418 hardware result

Operator attempted unlock and Home swipe; the visible Lock Screen
remained frozen. The run's intact SWEETLOG retained 2,410,454 bytes
(25,661 decoded lines; 418 flushes; no wrap). Android returned on
the original slot and boot_a was restored and independently hashed
against the stock backup. No user files or modem settings changed.

SpringBoard/UIKit hit testing reached SBHomeScreenWindow and
SBIconListView. The presenter still converted XR frames through at least
frame 900, with repeatedly flat samples after the transition as in
K414. This is not simply failure to unlock or presenter thread death.

There were zero paired presenter cache records, even though the
display was actively converting XR frames past 120 s. Therefore do not
claim equal hashes across maintenance or exonerate the presenter cache.
The added witness imposed shape exclusions (zero planes and exact CTR
line size) stricter than the conversion itself and emitted no rejection
record. The measured runtime format/stride alone does not prove which
condition rejected each frame.

In the independent reuse test, all four Store variants now hit a
consumer mismatch at phase 2 (BGRA8 and XR10, split and same buffer).
All four read the expected values after scoped cache maintenance, and
all four GPU-copy results matched. Exit 1 is the genuine pre-maintenance
regression, not a test setup failure. This extends the isolated
K416-reuse visibility result to both formats, but still does not prove
the composed XR scanout sees stale memory.

Next run combines a shape-safe, reason-logged presenter probe and
the passive producer/texture/fence trace in one boot, with unchanged
ramdisks, GPU behavior, and no additional GPU readback or waits. No
reason to flash the old K416/K417 images separately.

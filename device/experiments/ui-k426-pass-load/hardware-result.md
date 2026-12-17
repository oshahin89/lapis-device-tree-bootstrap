# K426 hardware result (2026-12-17)

The operator again saw black flicker. Battery/shortcut remained incomplete;
no visible unlock, Home Screen or Settings. K425 is the better observed
visual baseline. Full 4,198,400-byte SWEETLOG saved privately, unwrapped,
281 flushes, 1,582,534 payload bytes, 16,886 lines. Restored stock boot_a and
independently verified the complete readback against the stock SHA-256
93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90.

The on-boot content suite exited 0, all 16 first consumer reads matched
in the four defined Store scenarios. There are 12 stable equal before/after
presenter cache-invalidation pairs. 426 complete target records had
successful fences and no reported command-buffer failure or deferred-draw
omission. The separate legacy hmtest/mtltest/Gallium binaries did not run
in this capture; do not infer their status from the content suite.

The installed candidate contained the new bounded RT2 witness but the
complete capture has **zero** occurrences. The witness requires a known
commit timestamp, an RT2 DontCare load, an immediately preceding render
operation with the exact same attachments/mips, and no keep-all override.
It cannot exclude other attachment masks or untraced operations.
A sampled failing full-screen command buffer begins with DontCare mask
0x06, followed by continuation draws with zero load mask. The captured
offscreen pass entry masks include 0x02 with explicit color-0 clear;
they do not prove an extra clear of color 0. The paired final batch wrote
all three attachments, group 1 sequence 134 completed, and the presenter
fingerprint equals the pre-swap output (f3221845). Across K426 producer
samples the two surfaces settle at f3221845 and fb93f754; in K425 they had
settled at e60fa3fd and 7afd96e5. These are sparse fingerprints, not a
scanout capture or proof of which frame flickered.

Audit: per-encoder actions are spent after a recorded draw, empty encoders
emit outstanding explicit clears, and only the first parallel sub-encoder
inherits load actions. K426 nonetheless converts every nonzero DontCare
bit, including color 0 and auxiliary color, to zero, regardless of the
previous render operation. It can add a full-Gallium-attachment clear
when the previous K425 identity heuristic would suppress it; a clear can
split a dirty batch and replace pixels the later draws don't touch.
The dedicated live RT2 witness never fired, so the offline reproduction
is not evidence that this mechanism caused the physical regression.
Retire the broad intervention instead of narrowing around an unobserved
RT2 case. Keep the exact K425 load/store code and the K424 CPU fix.

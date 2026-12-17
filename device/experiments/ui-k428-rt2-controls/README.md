# K428: calibrated attachment-2 controls without changing rendering

Applies the two test patches in order to K427's test source after
ui-k425-k427-isolation/k427-test-controls.patch. The tested K427 adapter,
shader-cache setup, stock backup, kernel, boot arguments, and modem
are unchanged. The verified 96-entry embedded APFS comparison changes
only /bin/lapis_content_test. The old on-boot job is unchanged; this
executable now spawns isolated children in order: native nonzero copy,
RT2 BGRA8, RT2 XR10, the existing Store matrix, live draw, and live blit.
Each is bounded and reports its own status. The old SIGSEGV no longer
prevents subsequent modes from being attempted; it is not claimed fixed.
Live modes retain checkpoints on both sides of encode, submit and readback.

The RT2 writer produces exactly 0.5 in a scissored quadrant of a cleared
R32Float attachment. The same-pass fetch compares against exactly 0.5,
writes a known nonzero output to color 0, and is checked via first-read
IOSurface contents. Afterwards a separate fragment texture read samples
the stored mask into another IOSurface; this distinguishes tile fetch
from stored coverage in the small fixture. Test both BGRA8 and XR10 and
two quadrant positions. This is not CoreAnimation: no RT1 or discard
policy is exercised and the control does not locate a live compositor
defect. In particular do not infer real mask values from fence success.

Host AIR-to-NIR verified a float color-2 store and a coherent
FRAG_RESULT_DATA2 fetch. The standalone binary compiled and was signed.
A host fixture forced a child SIGSEGV and a nonzero exit, and verified
the later blit still ran; the six existing host regressions passed.
No positive control has yet been observed on the handset.

Interpretation: existing Store successes stay separate. Native nonzero
output is a prerequisite to accepting a readback oracle; compare mask
sampling and same-pass fetch independently. If they both pass, trace
actual CoreAnimation inputs, coverage and XR output rather than replacing
the translator on suspicion. If they diverge, isolate that boundary first.
No cache stage/write or storage benchmark is part of K428.

Verified boot image SHA-256:
ed37ca410cc9ce772c28ddc957b43f1a08f1f404b31207eb4ec8263446cbf0c4

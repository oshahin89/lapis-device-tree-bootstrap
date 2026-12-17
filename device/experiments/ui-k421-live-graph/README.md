# K421: validate the real multi-tile GPU read before interpreting it

K420's live two-phase copy produced the all-zero tile signature on both
the final XR target and two distinct private inputs. The CPU alias showed
a different tag and unchanged presenter results across maintenance. A
successful submit/fence did not validate the diagnostic copy. This build
corrects that measurement; no conjectural compositor change is included.

Before copying live tiles, feed a nonzero coordinate-dependent pattern
through the same format, 4x4 copies, placement and scratch read path, and
compare every output pixel. Initialize its destination to a distinct
sentinel. If the control fails, do not issue or interpret a live copy for
that format. Read the public CPU alias before and after the live scratch
copies to detect a changed observation. The control validates copy
geometry and the scratch/readback route, not large imported-source
stride, other GPU clients, or physical scanout. A matching control does
not make a sparse sample a full-frame proof.

Host-checked with the actual control function against fixtures for an
exact copy, an untouched destination, zero-only read and fence timeout.
K420 exercised the same live activation logic successfully at 105 and
118 s. This build makes at most one calibrated attempt on either side
of 117 s and only inside that recorded 105–145 s live window. No added
work outside this diagnostic, no new global cache maintenance. Same
K419 kernel/presenter, boot arguments and Android tail, verified 64 MiB
layout and stock hash. APFS comparison verified only the signed
instrumented plugin changed (96 paths). No modem or CPU fallback changes.

If controls fail, focus on the copy/readback path; do not call it a
real GPU/CPU difference. If a valid output differs between GPU and
stable CPU, compare the same per-surface ownership transition and
consider an imported-source-specific read path only. If they agree but
the display is frozen, use the sampled input and pass identity to trace
the first repeated upstream content. Hardware success still requires
visible Home, responsive swipes and a passing GPU regression suite.

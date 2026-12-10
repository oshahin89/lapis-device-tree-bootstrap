# Host-only readiness audit; k228 image unchanged

The k228 producer uses the same pre-conversion 12 x 12 grid and
low-word/high-word ordering as the k221 presenter. It verifies a
direct IOSurface, dimensions, stride, and stable double read. The
presenter does not emit an allocation-generation token (its gen0 is
a draw counter, zero for these surfaces). An ordered matching surface
ID, an unambiguous fenced submission, and no *logged* intervening
submission make a comparison candidate, not proof of the same backing
generation. Do not relabel a lookup failure or absent pair as stale.

Replay feasibility: injected artificial producer records into copies of
historical trace text in memory, with fake hashes and assumed sampling
ends 50/250/750 us after matching fence records; applied a 400 ms global
sampling interval and 82 s gate. In k226's event timing, 17/9/6 of 52
proposed records survived pairing. In k223's previous timing, 50/33/22
of 179 survived; that run still has no presenter records after
233.131 s, unlike the k226 fixed-content tail. Fake hashes are not
measurements; this is only evidence that conservative time gates
can accept some candidates rather than reject all of them. It does
not establish capture count, freshness or onset coverage on hardware.

The existing 4 MiB ring retained the full k226 and k223 traces
(1,626,369 and 2,534,842 bytes). k227 at about 13 minutes wrote
4,459,484 bytes and lost its start. k228 adds at most 190 bounded
producer lines (<44 KiB); unrelated traffic still controls retention.
On any future authorized run, check visible motion briefly, observe
the first freeze, allow ~10–15 s for post-onset evidence, then return
to Android and pull immediately rather than leaving the frozen UI
running. Verify ring wrap and coverage before interpreting absence
or onset. No further flash or boot-image change for this check.

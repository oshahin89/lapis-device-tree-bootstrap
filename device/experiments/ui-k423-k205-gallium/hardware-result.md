# K423 hardware result (2026-12-17)

After three minutes: same frozen Lock Screen, black flicker, incomplete
battery/shortcut artwork, no visible Home on swiping. Captured 4,198,400
bytes of SWEETLOG unwrapped, 445 flushes, 2,485,789 payload bytes, 26,433 lines.
Restored stock boot_a and independently verified readback
`93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`.

The matching test boot readback pins the K205 Gallium bytes. K423 omitted
both modern NIR-cache counters and the unavailable weak batch traces as
expected. Backboardd compiled specializations and recorded at least 600
buffers / 36,171 draws without command-buffer errors in that sample.
Nine sampled presenter waits completed successfully (group 1, sequences
142–1056). The existing standalone test reached real rendering and its
independent full-size GPU copies matched expected bits. This gives direct
evidence that the old library operated with the modern kernel/Metal setup;
it does not certify every pipeline. A compressed-texture rejection was
logged; that does not identify the missing UI glyphs.

K423 repeats K422's freeze on both the old and current backend, and 13
paired presenter reads remained equal around scoped invalidation. SID 1
held `21d779a5`, SID 3 `ad44438d` after startup, through nine swaps in the
sample window; UIKit reached `SBDockIconListView`. The current Metal adapter,
CoreAnimation/root/OS state and kernel presenter remain in the comparison,
unlike original K205 which displayed Home/Settings. Do not rule out their
interactions or every Gallium defect, only the later Gallium binary as
a sufficient explanation by itself.

K423 reproduced all four standalone Store cases failing on the regular CPU
IOSurface read lock, followed by all four matching after scoped invalidation
and all four matching the full-size GPU copy. The failure exists with both
generations of Gallium. K420/K421's unreliable partial-copy control is
not used as evidence here. The CPU alias issue is concrete, but this result
does not establish that it causes the live Lock Screen freeze.

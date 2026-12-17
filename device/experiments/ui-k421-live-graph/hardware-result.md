# K421 hardware result (2026-12-17)

Lock Screen still frozen after unlock/gesture attempt; Android and USB returned.
Captured the complete 4,198,400-byte SWEETLOG region (unwrapped, 420 flushes,
2,580,115 payload bytes, 27,034 lines). Restored stock boot_a and independently
verified readback SHA-256
`93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`.

The sole live attempt (CB 108734582, output SID 3) rejected **both** known-pattern
controls: `calibrated 0/0`, `count 0/0`, `valid 0/0`. No live GPU tile was
accepted. The stable CPU tile witness `e689c955` is not GPU data. Discard K420's
all-zero small-scratch fingerprints as evidence about rendering. The shared
Gallium rectangle copy dispatches either a blitter draw or CPU fallback,
returns void, and the matching read maps the resulting resource after waiting.
K421 did not distinguish source upload, partial copy/writeback, scratch
readback, or a failed precondition. The K416-reuse full-size copy uses a
different full-texture geometry and does not validate this route.

For that CB, op 143 produced level 0 of the 960x704 RGBA16F intermediate.
Panfrost batch 34 verified the resource as attachment 0 with writeback enabled,
group 1 seq 121, fence success; op 144 bound it in fragment slot 4 (not proof of
sampling). The final attachment batch 57 (after op 249) reported writeback 07,
group 1 seq 144; presenter swap 105 on SID 3 waited on that exact sequence and
reported the same preconversion XR tag, `5c00b02d`. The tag persisted through
swap 133 (different fence, seq 375) and the later witness at 169.171 s.
K421's 11 stable pre/post scoped-invalidated pairs all agreed; UIKit continued
hitting Home views. This is an unchanged CPU-visible output before XR conversion,
not a GPU-content comparison, nor a measurement of the panel destination.

K414's whole-surface repetition and K419's 14 same-frame equal cache witnesses
match this boundary. K418 missed its presenter gate; K420 had 12 equal presenter
pairs but uncalibrated GPU results. The standalone reuse test again found four
CPU-visible stale results across BGRA/XR; scoped invalidation and the full-size
copy corrected all four. That separate defect is not evidence that the live
presenter needs more cache flushing.

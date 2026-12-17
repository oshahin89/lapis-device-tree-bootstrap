# K425 hardware result (2026-12-17)

Observed on hardware: no black flicker during the test; Lock Screen stable,
but battery glyph and shortcut still incomplete, unlock and swipes not
visibly reflected, and Home Screen and Settings not visually reachable.
Full 4,198,400-byte SWEETLOG saved privately; unwrapped, 500 flushes,
2,929,132 payload bytes, 30,412 lines. Restored stock boot_a, independently
verified readback against the original backup (SHA-256
93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90).

All four defined Store scenarios still pass: 16 matching first consumer
reads, no retry/fallback, total suite exit 0. The presenter sampled 13
stable, equal pre/post scoped invalidation pairs (K424: 12); neither run
showed a changed pixel sample after that invalidation. K425 presenter
samples change during startup, then settle by 100.968 s to 7afd96e5 and
e60fa3fd on the two scanout surfaces, with matching late producer samples.
K424 instead settled at 3835d100 and f3221845. Those are sparse tags, not
full pixel buffers or a panel capture. Both builds logged ordinary
swaps; neither reported presenting a surface before its GPU work in the
periodic summary.

K425 logged 1,714 complete target-trace records with successful fences,
zero command-buffer failures and zero recorded deferred-shader omissions
(K424: 1,691). The omission counter does not count clipping at Metal encode
time. The actual compositor chose the path-blit, path-clear, cubic, and rect
pipelines and the same full-size R32 coverage attachment as K424; the logs
do not have per-draw snapshot provenance. K424's two bounded logs from the
map-shrink path have no K425 counterpart, consistent with the safeguard
taking effect but not direct proof of which live draw it affected. The
changed output tags and only-adapter binary difference are consistent with
K425 improving presentation; the precise reason flicker stopped is not yet
proven. UIKit still hit a Home icon and dock without a visual transition.

# Exact K425, cold shader cache

The operator saw flicker and an extremely dim, frozen Lock Screen after
about seven minutes. Swipes and unlock did not visibly update it. This is
different from the black warm replay, not a recovery. Full SWEETLOG:
4,198,400 bytes, 526 flushes, 3,326,143 payload bytes, 34,556 lines, no wrap.
Stock boot_a was restored and independently matched the full stock hash
93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90.

## Compilation and stability

The readback-verified archive with no previous shader files was loaded as
generation 371. It contained empty NIR and Mesa directory trees (no native
Hakios stage files or baked seed on this build). The first NIR reports
show zero disk hits and one then two misses/builds; subsequent same-run
hits follow new saves. Last reported cumulative count: 346 disk hits,
304 fresh stages, 303 saved. The standalone content test passed all 16
defined Store reads and exited 0. Three logged specialization waits
completed (161, 19 and 99 ms, no timeout). No GPU shader compile failure
was identified. This establishes that up-front compilation proceeded
and GPU work continued to approximately 487 s; it does not prove every
app pipeline ever requested had completed. The Mesa log does not expose
separate hit/miss counters, but pre-run persisted files were absent;
inventory the post-run archive as evidence of new Mesa writes. The AS2
startup fault and later nonfatal 0x858 were present in warm captures too.

SpringBoard aborted once during its early WallpaperKit CollectionsPoster
snapshot path, from a RunningBoard assertion deallocation, then
relaunched. BackBoard continued; UIKit later hit Home icon-list views.
The sampled workload changed from roughly 124 to 114 operations near
those touches (15–19 inner submissions); this happened without a visible
Home transition. 3,695 recorded command-buffer completions had successful
fences and no logged omission. Successful fences do not verify content.
This crash can disrupt startup but does not by itself explain the later
stable alternation or the warm freeze without that crash.

## Brightness: command level versus source pixels

Panel power-on was requested. Logged DCS raw brightness rose to 3541/4095,
comparable with the original (3088) and warm replay (3351). This is the
command accepted by the driver, not measured panel luminance.

Original late BGRA samples: 13,044 of 13,104 nonblack, center ff374931.
Warm replay: 0 or 72 nonblack, center ff000000.
Cold replay: 0 or 13,038 nonblack; the latter have center ff010101.
The cold near-black surface is already nearly black in XR:
center ffff01360196014e, which maps to ff010101. Sampled black/near-black
alternation is present before scanout, with settled completion tags
f3221845 / 31b35684. One strict group/sequence match ties swap 322 to its
producer with the same tag; 19 scoped cache pairs were stable/equal and
one raced. This supports incorrect compositor output by the XR producer
boundary rather than a simple brightness setting. It still does not
identify the faulty producer input or exclude a separate panel issue.
The old uncalibrated GPU-copy controls cannot establish those inputs.

## K427 controlled next test

Generation 372 is the latest intact output of the K425 test. Its later
save toward the other slot was interrupted when Android returned, leaving
that slot's header empty. Back up and validate 372 before using the empty
inactive slot. Reuse the byte-for-byte cold input body from 371 for K427,
changing only the slot envelope and generation to 373. K425's newly built
caches are not part of the input. Keep the independently archived warm
caches from generations 369/370. K427 warm regression status stays
incomplete: signal 11 before the first new draw-control result, blit not
reached. Do not rebuild its executable for this exact-image comparison.

Generation 372's verified post-run snapshot contains 162 NIR v2 files,
no v1 files, and 83 newly produced files in Mesa's cache subtree.
This independently corroborates fresh Mesa disk-cache population.
Its save is earlier than the final 303-saved NIR counter and the two
numbers should not be treated as conflicting totals.

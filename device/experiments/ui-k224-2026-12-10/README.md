# k224: trace shared surfaces through compositor draw recording

Base is the k222 image. Keep its touch, frame fingerprints, render
target and fence traces. Add compact metadata for large shared color
targets in Preferences, SpringBoard and backboardd, gated by the
existing touch_lat=1 flag. Not all process stages are guaranteed to use
the plugin; no record is not evidence of no app output.

Each H batch record has role P/S/B, commit/done clocks, fence/result,
counts D/C/S/E (accepted draw, clear path, omitted shader draw, error),
and up to eight distinct relations. Relation format is
kind:targetSurface:sourceSurface:fragmentSlot:fallback:seed:dontStore.
Slot 31 means no fragment slot was offered; source zero may identify
an ordinary intermediate texture. D means the backend accepted the
draw, not that it sampled every offered texture, stored pixels, or used
the new contents. The seed is the existing fallback read recorded at
encoding, not proof of upload success; direct imports have no seed
in this trace. dontStore is the request. An overflow count and per-role
line cap distinguish incomplete metadata. No extra GPU submissions,
readbacks, IOSurface lookups, or rendering changes are introduced.

Apply metal-handoff-trace.patch over the k222 instrumented Metal source,
not over unrelated dirty workspace changes. Clang 21 produced the plugin
and build passed link, pacstrip and signing. The parser passed synthetic
accepted/omitted/clear/error and overflow/filter checks. The k222 log
produced an explicit no-metadata result.

APFS comparison checked all 83 entries and verified that only the plugin
changed. The packer reconstructed the verified k222 payload first, used
the same kernel and md0, verified the output image and preserved the
Android tail byte-for-byte, with the original boot container size of
64 MiB. No phone access, flash or hardware run in this preparation.

For the next physical test, unlock, move across Home pages, then open
Settings. Compare a successful entry against a stale one if both occur;
retain the ring after return to Android. Examine chains from probable
app/transition surfaces into the display target, contrasting omitted
draws, accepted draw/fence evidence and the original frame fingerprint.

# k222: one trace from touch to display

k221 recovered a software unlock while the sampled raw XR10 input and
the physical Lock Screen picture remained stale. Use k222 for both Lock
Screen and Home reproductions; it retains the k221 kernel, touch
post/bridge-send timing, SpringBoard lock and queue probes, swap/fence
timing, and the raw XR10 / expected RGB / converted RGB / framebuffer
fingerprints. Do not change shaders, brightness path, or Spotlight.

The only RAM-disk file change is the backboardd Metal plugin. It adds
one compact `tl: K` record per completed batch when the existing
`touch_lat=1` diagnostics are enabled. Commit and wait-end times use
boot-uptime microseconds. The record has fence presence/result, batch
error, operation count, internal submissions (excludes the final flush),
and deduplicated ID:flag entries for render/clear colour attachments and
blit destinations of successful backend calls. IDs are IOSurface IDs,
or zero for unnamed storage. Flags: draw 1, clear 2, blit 4, copied
fallback storage 8. At most eight distinct IDs per batch; omit=1 marks
a truncated list. No new GPU reads/flushes, raw pixels, addresses or
unrelated service logs. Neither a listed attachment nor a completed
batch proves a GPU store into that IOSurface; fallback texture storage,
discarded stores, and batches without direct IOSurface destinations are
important diagnostic outcomes, not evidence of zero GPU work.

Use one handoff for testing: unlock and swipe on Home without search.
If the visible image freezes, perform a distinct swipe and one screen
off/on, then return to Android and extract the full ring. Keep the run
reasonably short after reproducing to retain the beginning of the ring.
You can repeat in the same build and change only the reproduction.
`trace_summary.py` checks ring wrap, matching touch posts/sends, valid
XR10 fingerprint comparisons, stable content by surface, and matches
successful candidate target IDs before swap ready in a configurable
time window (250 ms match limit). A match is a correlation, not proof of
ownership or physical scanout. Check original lines around the symptom
if markers are interleaved or timestamps disagree.

Host verification: uninstrumented clang-21 plugin rebuilt byte-identically
to k221's installed plugin before adding the patch. The rebuilt APFS
ramdisk was read back on the host; all 83 entries retained their paths,
types, owners, modes and file contents except the plugin. The old k221
boot payload reproduced exactly. New payload round-trips with the same
kernel, md0, Android tail, trailer and vbmeta. No phone write or hardware
test performed for this checkpoint.

Prerequisite Metal backend source SHA-256: 90768eb77419b515b66af3f1a95f14e623a7f96b87ecdbb8711352cace91051b
Local k222 image SHA-256: cf9908e137b221852895c6a2b57310d8279333d46e3984fd83f9cac4b9a70665

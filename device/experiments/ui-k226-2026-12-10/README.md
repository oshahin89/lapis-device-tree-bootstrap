# k226: single-variable bounded shader-variant wait

Based on verified k225, with all its probes retained. For large direct
BGRA/BGRA-sRGB IOSurface targets in traced backboardd only, a draw
may wait for an already queued (or just queued) shader specialization.
The wait uses one monotonic deadline 200 ms after the first pending
variant in that command buffer, not per draw. This is an encoding-time
wait, before taking GPU/submit locks. The condition wait releases the
program mutex and re-finds the key and checks the program generation on
wake. It does not compile the full shader on the caller thread.

An already-ready shader is unchanged. Timeout, failure/missing entry,
generation change, wait error and variant table full retain the old
skip behavior. The worker signals after cache update, and a program
state change signals while invalidating the generation. Bounded J
records report total time in the helper and ready/timeout/dirty/
missing/full/error counts, keyed by existing commit time. Their
emission cap does not gate the wait. No replay or change to the
legacy unsupported-draw handling or driver GPU recovery.

Run test_spec_wait.py with the generated instrumented.c to compile and
exercise the exact wait helper on the host with a fake condition
variable/clock, including moved/invalidated key, missing key, spurious
wake, wait error, timeout and exhausted budget. The plugin also built
with clang 21 and passed link, pacstrip, signing and image checks.
All 83 APFS entries checked; only the plugin changed. Reassembled the
original k225 payload first; k226 uses the same kernel, md0, Android
tail and 64 MiB boot size. Nothing was flashed for this preparation.

Criteria on device: use the same Home -> Settings sequence, then
compare J counters, targeted H omissions, frame tags and whether
Settings actually becomes visible. If no scoped J wait happened,
the behavioral hypothesis wasn't exercised. If pending omissions
drop but the freeze remains, don't interpret the wait as a fix.

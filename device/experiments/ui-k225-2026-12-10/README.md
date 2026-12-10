# k225: bounded BGRA content fingerprints at existing fences

Built over k224, preserving touch, frame, and compositor-handoff traces.
Backboardd nominates a large direct 4-byte shared surface at an
accepted, non-discard draw: P for a render target and C for a source
offered to an extended-range final target. Selection is independent
of the k224 edge-array overflow. After the existing fence succeeds
(and only then), its completion worker probes up to three candidates
per batch. The diagnostic issues no GPU jobs/readbacks or rechecks of
GPU fences. It uses a read-only IOSurface lookup and an avoid-sync
lock; the lock does not exclude writes by the GPU in this port.

Only validated, matching-size, one-piece BGRA layouts are sampled.
Two volatile CPU reads hash an 8-by-8 grid; the log contains timestamps,
surface ID, seed bracket, compact hash and aggregate variation/light
counts, never image bytes. Status 0 means matching reads with equal
seeds, 1 lookup failure, 2 lock failure, 3 layout rejected, 4 unstable,
and 5 unlock failure. C is intentionally after the consuming fence,
NOT an observation at the instant of hardware sampling. Bound: 96
attempts in the process, six per surface/role, at least 350 ms apart
for that pair. A missing observation is not proof of no drawing.

When consuming the trace, only align usable P/C samples of the same
surface if the producer sample ended before consumer commit and the
observed age is close (default 2.5 s). Check intervening batches,
seed and possible cache aliasing. Match the consumer batch to its H
record and candidate final target, then check the existing display
fingerprint around its present. Do not compare BGRA and XR hashes as
if equal encodings were expected. A stable CPU hash alone cannot prove
hardware sampling or the producer's image content was complete. A
working Settings entry under the same probe is the positive control.

Clang 21 build/signing checked, exact C sampler and synthetic pairing
tested, and the older k224 capture explicitly has no content probe.
All 83 APFS entries checked; only HakiosMetal changed. Original k224
payload reproduced exactly before repacking, keeping the same kernel,
md0, Android tail and 64 MiB boot size. Not flashed or run on hardware.

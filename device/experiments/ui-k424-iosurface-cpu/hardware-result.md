# K424 hardware result (2026-12-17)

The operator waited three minutes. Lock Screen still frozen, black flicker,
battery and shortcut still incomplete, Home and Settings not visibly reachable.
Captured the full 4,198,400-byte SWEETLOG allocation, unwrapped: 545 flushes,
3,063,827 payload bytes, 31,874 lines. Restored stock boot_a and independently
verified readback `93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`.

The standalone test returned **0**. All four defined Store configurations
(two formats, one and split command buffers) matched all four consumer phases
on first read: 16 matches and zero failures. No retry/invalidate or independent
full-size GPU-copy fallback was needed in this run. DontCare contents are
undefined and reports on those cases aren't failures. This closes the
reproducible public IOSurface CPU-read/coherency failure on this test while
showing it does not, by itself, resolve the live scene.

Twelve stable CPU-side presenter pairs still matched before/after scoped
invalidation. In the longer command-buffer completion samples, SID 3 repeated
tag `f3221845` 97 times over 83.865–493.920 s; SID 1 repeated
`3835d100` 93 times over 88.813–493.421 s. The completion witness is a
CPU alias, not an independent GPU read. UIKit reached Home's icon list,
an app icon, and the dock despite the operator seeing Lock Screen.

At 148–150 s the workload changed from roughly 185-op plus 54–71-op
buffers to recurring 141-op buffers; the sampled completions reported no
command-buffer error or omission and continued rendering into alternating
scanout SIDs. At 149.164 s, the presenter still saw SID 3's existing tag.
One selected 8-byte upstream input sample matches a 384-byte all-zero
fingerprint, but these sparse reads are from CPU-mapped private textures
after completion and do not establish what actual shader coordinates
sampled or whether the candidate mattered. No use is made of the failed
K420/K421 copy control.

The application was sending GPU work; the producer output remained static
before XR conversion in the sampled interval. Physical black flicker was not
captured continuously, and the icon/shortcut cause is not yet proven.

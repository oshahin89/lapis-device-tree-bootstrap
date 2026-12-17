# K426: apply coverage load policy at the Metal encoder boundary

K425 stopped visible flicker without restoring animated transitions or the
missing glyphs. Keep K425's live-input coverage safeguard and K424's separate
IOSurface CPU-read repair. Source audit: each render encoder gets its own
zeroed binding state; bulk buffer binding calls the ordinary setter, offset
updates invalidate snapshot provenance, and temporary clipped geometry
restores its old binding bits. The guard is not inferred from static
pipeline logs alone. Scratch allocations are encoder-owned slices;
hardening exact slice lengths and proving raster state/fragment side effects
would matter if a remaining failure is shown inside the immutable-only
optimizer, but they are not changed here.

K425's live BackBoard passes have format-55 (R32Float) attachment 2,
with DontCare load/store. The inspected path-blit reads attachment 2
through framebuffer fetch, writes the masked blend to color 0 and writes
zero to attachment 2; the path-clear also writes color 2. AIR-to-NIR and
Bifrost select RT2, and the live path pipeline declares RT2 writes, so a
generic read-only preload problem isn't established. K425 boots with
metal_keep_aux=1, so the old mask can survive between passes. Starts of
different Metal encoders may reuse the exact same target tuple and levels.

The revision introduced by c3a96eb derives first draw from *texture
tuple inequality* while actually applying DontCare as a zero-initialized
attachment. Consequently, two consecutive encoders targeting that same
tuple can skip initialization in the second. The real backend predicate,
executed offline in the regression test, leaves 0.75 old coverage
visible to a framebuffer fetch where the zero policy requires 0.0.
It preserves explicit clears regardless, explaining how a fresh primary
target could still be blended with old coverage. Metal leaves DontCare
undefined for the app; this correction makes the adapter's existing
deterministic policy internally consistent, not a new Metal guarantee.

Fix: honor the per-operation actions recorded by the encoder rather than
guessing from attachments. The encoder already spends the clear and
DontCare loads after its first recorded operation so continuation draws
do not reclear, including parallel sub-encoders' Loads. No changes to
store decisions, shader code, blending equations, cache maintenance,
GPU wait policy or GPU enablement. The old tuple is retained solely for
12 bounded witness lines for affected RT2 boundaries in real workload;
no GPU readback or synchronization is added.

Local regression compiles the exact old and new C decisions and covers
second-encoder RT2 reuse, same-encoder continuation, explicit clears,
first pass equivalence and the existing keep-all override. K425's binding
regression also passes unchanged. Candidate adapter exports, dependencies
and plist match K425. Packaging checks only that adapter changes and that
kernel, boot args, DT data and Android tail stay identical.

Whether the repeat-boundary defect occurs in the live failing frame and
whether it explains missing icons, freeze, both, or neither remains to be
verified on hardware. The hardware test must check stable flicker-free
display, both glyphs, unlock, Home gestures and Settings, and rerun the
GPU regressions. The original raw logs and boot backups stay local.

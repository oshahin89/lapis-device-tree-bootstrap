# K425: don't trim path draws from mutable Metal buffer contents

K424 fixed the independent IOSurface CPU read test (all 16 defined consumer
phases pass) but did not fix the visible scene. K423 replaced the exact K205
Gallium library with the current kernel and Metal adapter intact; GPU work and
copies executed but the scene still froze. K422 recompiled shaders into a new
cache and the freeze persisted. Don't repeat cache invalidation, compiler
rollback, or calibration-only flashing for the same question.

The K424 BackBoard capture shows active path_blit/path_clear optimization on a
1242x2688 scene with a format-55 coverage attachment at color 2, including
short, scissored passes. Local inspection of the installed iOS 27.2 QuartzCore
shader confirms that the blit reads coverage from framebuffer attachment 2 and
writes masked color and clears coverage. Native AIR-to-NIR retained that
framebuffer-fetch location. This doesn't by itself validate final GPU lowering.
The capture changed draw counts after input (no omissions in the correlated
command buffers) without changing the prepared content. A bare swap/scanout
delay doesn't explain that witness; the exact intermittent black frames
and missing glyphs aren't fully localized.

There is a reproducible correctness hole in HakiosMetal's active mask
optimization: it reads application-owned edge, transform, and rectangle
buffers while encoding, then clips or drops the later actual GPU draw as if
the original bytes were fixed. Metal buffers remain live until execution; in
particular the app can update a buffer before committing. The CPU geometry
map then describes different data than the GPU draws. This can clip a valid
path even when the command buffer and its fence succeed. The offline
`test-coverage-binding.py` uses the real geometry tracker and a shortcut-sized
rectangle: a late buffer update makes the old cut return zero despite
coverage in the rectangle; the new gate preserves the original path.

Only infer mask contents from the encoder's own `setVertexBytes` copies.
Unknown/mutable geometry, indexed draws, and indirect mask writes leave the
map conservative. Still optimize verified immutable draws; do not change AIR,
Panfrost blending, attachment stores, fences, scanout or GPU enablement.
This fixes the demonstrated encoding/execution mismatch. Whether that
mismatch explains the observed UI symptoms still needs the hardware run.

The compiled unmodified adapter was byte-identical to the K424 adapter.
The sole new exported symbol is the internal Objective-C binding-state
ivar; entry points and dylib dependencies are unchanged. The signed candidate
uses the unchanged K424 kernel and verified IOSurface fix, boot args, modem,
CPU fallback and existing content test. APFS contains only the adapter change.

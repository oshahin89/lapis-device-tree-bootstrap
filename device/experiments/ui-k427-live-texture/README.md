# K427: refresh live buffer-backed texture inputs at submission

Build on K425, not on the K426 experiment. K426 restored flicker, and
its new bounded RT2 witness never fired. K427 restores K425's exact
load/store behavior and coverage-binding guard and retains K424's
IOSurface read fix. There is no new clear, discard policy, cache flush,
explicit fence, wait, or change to GPU enablement.

K425 BackBoard already reported hundreds of shadow uploads and thousands
of unchanged checks in real use. These logs pool multiple backing types
and don't prove the missing glyph took this path. However, the adapter
has a discrete render correctness bug: buffer-created textures are
GPU shadows whose CPU bytes are checked while recording a draw or blit.
A valid CPU update between encoding and commit reaches neither that
texture nor the later draw. The host test uses the real upload, comparison
and routing code and demonstrates bytes 0x31 being submitted instead of
0x96 with the old timing, then the expected 0x96 with the new timing.
Unchanged bytes do not trigger an extra upload.

Move CPU buffer-shadow refresh to the consuming draw/texture blit during
submission, before opening or clearing the framebuffer. Do not change
native texture or IOSurface shadow timing, metadata, upload counts for
unchanged resources, or the texture layout. This does not claim to
implement CPU visibility of arbitrary GPU writes to texture backing
buffers or add a wait for such writes. That is a separate aliasing problem.

The already scheduled on-boot content suite now also tests draw and blit
separately with a nonzero positive control followed by a CPU write after
encoding. The old Store matrix is unchanged. These tests are compiled and
signed but require hardware. Offline, the K425 baseline adapter built
byte-identically, the candidate's exports, plist and dependencies match,
and only the adapter and content test changed in the verified 96-entry
APFS manifest; kernel, stock backup, CPU fallback, modem, boot arguments
and Android tail are unchanged. The bit-exact adapter/readback oracle does
not prove visual recovery. Check flicker, glyphs, Lock Screen unlock,
Home and Settings alongside every defined content check.

The historical K226 host wait test's fake clock assumed all relative waits
had zero whole seconds. The active 1 s budget already violated that
assumption on both K425 and K426. The fixture now advances using both
timespec fields, passing on baseline and candidate without changing GPU
wait logic or timings.

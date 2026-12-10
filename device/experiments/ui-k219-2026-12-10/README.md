# k219: distinguish frozen content from stalled presentation

User reports the exact last visible picture survives display sleep/wake,
with no visible response to touch. This trial adds observation only.
At each completed compositor copy, log sparse RGB fingerprints from a
12-by-12 grid in the software backbuffer and CPU-visible framebuffer
memory. Also log the swap ID, first surface ID and generation, layer bits,
and dim level. The brightness-triggered redraw logs the same fingerprints
when it uses that path. Use the existing touch and framebuffer timing
markers to correlate. No pixels are retained; sampling can miss changes
between grid points. CPU-visible memory is not the physical panel, and
dimmed and undimmed tags should not be compared directly.

Built by replacing only the framebuffer object via the k218 kernel's
compile arguments and link filelist, in an isolated artifact directory.
The original k217 payload reproduced byte-for-byte using the prior kernel,
ADT and two ramdisks. The new payload retains both k218 ramdisks and
round-trips in the Android boot image; Android payload, boot arguments,
trailer and vbmeta are unchanged. Host fingerprint checks covered a
changed sampled RGB pixel, unchanged alpha, invalid stride and null input.
The patch was replayed and checked against the compiled source.

This is a prepare-only checkpoint. k219 was not flashed.
Repeat Home -> Search -> Home; make a distinct swipe after the freeze,
then one display off/on, before returning to Android. A short video with
the swipe and power toggle is useful if the kernel markers alone cannot
tie the visible freeze to the trace.

Baseline source SHA-256: e621f0bfed55b2cec4c6931028b0608a7493a7a45293f7201576db53d23561d0

k219 boot image SHA-256: ae8d8f895047a6892df0d66a8f94b7cc36f941e92087dbd69249de798d36aa69

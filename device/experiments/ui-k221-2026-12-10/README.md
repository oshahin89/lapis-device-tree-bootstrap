# k221: put the XR10 conversion between two measurements

User reproduced Home freeze on k220 without Spotlight. The converted
input and framebuffer were already repeating a stable pair indexed by
original surface ID. A measurement of the original surface was missing.

This isolated patch adds two tags to the existing layer-0 swap record:
`xr` fingerprints both halves of each sampled 64-bit XR10 word, and
`expected` fingerprints exactly the RGB bytes the conversion should
keep. Both sample the original surface immediately before conversion,
using the same 12×12 coordinates and normalization as k220's
post-conversion `input` tag. Compare `expected` and `input` for the same
swap; separately compare each tag longitudinally for the same original
`surf0`. An `xr` change alone can be discarded bits/alpha. Zero is
unavailable, not black. A changing expected value with stale converted
input is a lead in the conversion/read window, not proof of a conversion
bug: a concurrently changing source can affect adjacent samples.
No additional raw pixel content is logged.

If both original and converted stay stale per surface despite touch and
present completions, use the original surface ID and fence timings to
trace which buffers GPU work actually targets. Current generation zero
does not identify a render submission. Avoid inferring freshness from
command-buffer completion by itself.

The patch changes only the framebuffer object. The k220 payload was
reproduced byte-for-byte before substitution. The new image round-trips;
Android tail, boot arguments, ramdisks, trailer and vbmeta are unchanged.
The model files stay out of this test. Repeat unlock → Home (no search),
then one deliberate swipe if stuck and return to Android to collect the
whole log. The patch and build are verified on the host; no hardware
result at this checkpoint.

Local k221 image SHA-256: fad6568e21eb73af27ccc254bb294fdee8e530aa49e1522c8526413cba849351

# K438 v2 hardware result

The owner unlocked and navigated by touch, answered an incoming call
using known control positions, and completed a working call while the
physical display kept showing the dim, flickering Lock Screen. System
interaction, Home navigation and call audio therefore survived independently
of visible correctness. The capture contains two on-screen answer records.

## Capture integrity

Verified SHA-256
`a3f417255d5222e59af2676ee44c51f0962f4a08b47697523b058156e709373e`
and 4,198,400 bytes. The SWEETLOG v1 header reports 4,194,304 ring bytes,
6,490,852 cumulative bytes and 792 flushes. The complete retained ring
omits the first 2,296,548 bytes. No LOD MATRIX, LOD ORACLE or isolated
supervisor record survived. All eight matrix results are unknown.

The retained window contains 9,599 complete `tl: K` summaries with
fence=1, result=0, failed=0 and omitted=0. This explicit count differs
from the preliminary 11,493. There are 760 `tl: X` XR samples, including
one malformed fingerprint token. UIKit has 478 matched dispatch
entries. The Home and icon-scroll views both appear. One scroll
sequence moves from 639.33 to 437.33 to 420.00. The original unlock and
all early compositor stages are outside the retained evidence or
lack a unique transition identity.

The staged boot job starts the supervisor with inherited stdout and
stderr, and the K438 diagnostic source emits its results through
them. It creates no per-run result file. The capture shows var_store
saves, but that service saves the data volume and does not by itself
archive those console messages. No verified secondary copy of the
missing tests is available in the capture or inspected build artifacts.

## Display pipeline

The [offline audit](../ui-k439-display/audit-k438.py) joins wait,
XR-source swap and final framebuffer-memory tags by unique swap ID,
matching surface ID, success and ordered kernel timestamps. It finds
400 complete triples. All use one of two stable sampled tuples.

| IID | XR source | Converted BGRA | Framebuffer memory | Joined swaps |
|---|---|---|---|---:|
| Surface 1 | f3221845 | 845c3305 | 845c3305 | 189 |
| Surface 4 | 874d215f | 65125ec6 | 466d761b | 211 |

No joined swap reported a late write. The 27 full XR samples include
six black centers and 21 dark colored centers. The kernel's panel tag
samples its mapped framebuffer after composition and copy. It measures
memory, while physical readout and luminance are separate. The differing
BGRA and framebuffer tags for surface 4 can include layer composition,
scale or light-path effects. The difference is stable and by itself
cannot identify incorrect conversion.

The original call log clock differs from the compositor's clock. Use
log-order bracketing and the kernel's own swap times for comparison.
For one answered call the nearest complete swaps are 7575 and 7591,
both using surface 4 with unchanged XR, converted and destination tags.
For the other answer the nearest samples, swaps 9258 and 9277, alternate
between the two familiar tuples. No paired correct call-interface
frame appears. UIKit and QuartzCore activity continued around those
lines. These observations directly demonstrate stale sampled output
through presentation while the call state changed. They do not assign
a causal frame to a particular touch or call notification.

A stale XR producer or wrong upstream surface selection remains
possible. The sampled inputs do not show a new correct XR frame
that becomes wrong only after conversion. The sampled framebuffer
does change, so a single immutable destination buffer does not
explain those memory samples. Actual controller scanout address
and presentation completion remain unmeasured. The first divergent
intermediate and exact live blur sampler subresources remain open.

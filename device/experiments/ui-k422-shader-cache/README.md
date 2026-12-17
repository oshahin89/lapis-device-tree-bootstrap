# K422: isolate persistent shader artifacts across Mesa builds

The archived K205 GPU configuration rendered responsive Home pages and
Settings for minutes before a camera-associated freeze, not an all-day pass.
K205/207 used the same extracted graphics binaries. The same Metal plugin
also appears in K208 and K228, but K208 changed Gallium and introduced
persisted, optimized NIR across boots. Binary inspection confirms the K205
library lacks the LapisShaders NIR path and K208 includes it; K421 logs
hundreds of disk hits. K205's separate shared-memory allocation failure
was not seen in K421. K421 also completed the sampled attachment stores;
keeping auxiliary stores and waiting for first-use XR shaders did not resolve
the displayed freeze.

The custom stage cache hashed AIR, stage, constants, render-target state
and specialization bytes, but accepted serialized compiler internals
across Mesa/translator builds without including the producing build ID.
A newer library can therefore load earlier optimized NIR and skip current
translation/lowering. Key the on-disk cache to the current Gallium Mach-O
UUID using Mesa's build-ID helper. If unavailable, use the ordinary compile
path, not an unversioned cache. Retain caching for repeated uses and boots
of the same build; no changes to IOSurface ownership, blend/writeback rules,
GPU cache/fence policy, or CPU fallback. This fixes cache isolation, not a
confirmed cause of the physical freeze. The first run needs to rebuild
shader variants and is not a warm-cache performance measurement.

Candidate uses the exact K419 boot image, validated by APFS inventory and
byte-reconstructed packaging. Only the signed Gallium library changes:
current kernel, ADT, boot args, modem configuration, plugin and GPU tests
are preserved. K420/421's unreliable live copies are not repeated.
GPU regressions and visible gestures still require hardware verification.

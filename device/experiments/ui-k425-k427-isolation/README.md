# K425–K427 exact-image and shader-cache isolation

## K427 result and independent comparison

Flicker and freeze persisted, with battery and shortcut missing. Full
4,198,400-byte SWEETLOG preserved locally: unwrapped, 427 flushes,
2,660,290 payload bytes / 27,793 lines. Restored and independently verified
stock boot_a SHA-256 93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90.
All 16 initial Store reads matched; the standalone process then terminated
with signal 11 during the new draw scenario before its first control
marker. Blit was not reached. The full suite did not pass.

Unpacked actual boot images, not reconstructions. K425 SHA-256
4cd8907a722ecfa9a650caef2fb5e71b5920f3a5045034b46cfe38f000582872.
K425/K426/K427 have identical shim, XNU segments, early ramdisk, ADT,
Android tail and boot arguments. Their 96-entry embedded APFS manifests
differ only at HakiosMetal (K426 vs K425), and HakiosMetal plus the
content-test binary (K427 vs K425). All three contain identical
liblapis_gallium SHA-256 0774da9fe356b154089a6d2dbf9c1a56ec577618743ab963d2bc44584d6396dc
and UUID 348880132e103e5c8277dfba170051c1. Different adapter UUIDs don't
split the Gallium cache. All had warm NIR caches. The live saved state
varied: K425 loaded generation 367, K426 and K427 loaded 368, then K427
saved 369. Don't attribute flicker to one code change from these runs.

The archived known-good K205 image differs in shim, kernel, ADT, modem/
GPU tuning options, 82-entry userspace manifest, Metal adapter and Gallium
UUID. Early ramdisk and Android tail match. K423 already tried K205 Gallium
alone without fixing freeze. No test here excludes joint compiler, adapter,
kernel/DRM, resource-binding, pass, blend or present regressions. Do not
reflash old K205 wholesale; keep modern modem and K424/K425 fixes.

| Build | Panel | Completed target records without failure/omit | Scoped sample pairs | Settled sparse producer tags |
|---|---|---:|---:|---|
| K425 | No flicker once; frozen | 1714 | 13 equal | 7afd96e5 / e60fa3fd |
| K426 | Flicker and freeze | 426 | 12 equal | fb93f754 / f3221845 |
| K427 | Flicker and freeze, UIKit reaches Home dock | 903 | 12 equal | 1022694e / f3221845 |

Strict matching of commit, group/sequence, color-0 writeback, IOSurface,
timestamps and sparse tags ties K427 swaps 140 and 179 to their producer
samples. Their command buffers have different workload shapes: 230 ops /
56 inner submissions, and 160 / 7. K426 swap 113 also matches. Static
content before conversion is stronger than a panel-only explanation for
the sampled stalled frame, but these are CPU witnesses, not independent
GPU content. Slot-4 RGBA16F private producer samples have a zero-equivalent
CPU fingerprint; do not infer real GPU contents, since the previous
K420/K421 known-nonzero live-copy controls failed.

K427 now refreshes buffer shadows under the submission lock before a draw
opens its pass or a blit executes. A changed texture may trigger an upload
that finishes an older busy batch. Unchanged textures do not upload. The
capture does not correlate update count, backing kind and draw identity,
so actual relevance or timing effects on the failing frame are unproven.
K426's RT2 witness was absent and flicker survived restoring its old
load-action policy. No new rendering patch is justified yet.

## Cache audit and test plan

- Mali uses specialized NIR under /private/var/mobile/Library/LapisShaders
  and persistent Panfrost binaries below its mesa subdirectory. NIR v2
  namespaces compiler build ID, stage, AIR, function constants, relevant
  RT formats/blend inputs and known-buffer masks/values. The Mesa key
  includes the serialized NIR hash and variant key; its namespace
  includes renderer, dylib UUID and compiler/debug flags.
- Hakios wrapper configures /private/var/db/hakios-metal-cache or its
  /var/tmp fallbacks. Legacy native .stage keys include compiler build
  token, layouts, AIR, linked functions, constants and known bytes.
  Merely setting its environment variable doesn't prove Mali consumes
  that legacy stage store. The /hakios/share/hakios-metal-cache read-only
  seed was absent in all three manifests. In-process CSO/variant caches
  reset on reboot; do not target unrelated Apple caches.
- K422 changed the serialized NIR namespace and confirmed 264 rebuilds.
  It did not test all persistent caches. Its NIR restore preserves NIR
  itself but does not restore the separate air_shader_info.fbfetch_targets
  field used by the trace. Therefore warm-cache "fbfetch 00" does not
  establish that a draw had no framebuffer fetch.

Procedure: preserve and CRC-check both var_store slots locally, inventory
only shader cache families, then repeat the exact K425 image with warm
state and the same physical checks. K427 already has a warm comparator.
For the two exact-image cold runs, selectively isolate only the verified
cache families from the same input state, preserve everything else and
keep original caches restorable. Do not change kernel, adapter, GPU
configuration or boot args (even the existing var_store_skip flag).
Do not delete APFS files or overwrite any partition blindly. This
checkpoint performs no device cache write and does not claim a cold run.

Each cold run must show actual first-use compiler activity, no preexisting
entries, and sufficient settling time, then compare flicker, glyphs,
frame hashes, unlock, Home, Settings and regressions. NIR misses alone
do not establish no old Mesa binary was reused. Where existing logs do
not independently measure a layer, report the limitation. Only validate
live content with a known nonzero GPU control that passes on the same
path first. Raw logs, cache archives and binaries remain local.

Verified warm-state inventory, generation 369: 1,490 serialized NIR files
(1,094 v1 and 396 v2), 696 files in Mesa's subtree, zero legacy Hakios
native stage files, no links in those families. The v1 files remain on
disk but cannot satisfy the current v2 key and on-load header check.
Their presence doesn't mean the old compiler inputs have been reused.

Both private rollback slots were copied read-only and verified by the
archive CRC. Generation 368 and 369 cache-family inventory hashes match
for all three allowlisted families (including file and entry metadata).
Other runtime state differs; generation 367's cache bytes are unavailable
in those two slots. Warm replay therefore controls the image exactly and
uses the same observed persistent shader cache baseline as K426/K427,
without claiming to restore the first K425 boot's complete state.

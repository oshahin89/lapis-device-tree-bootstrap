# K429 R32Float writer and independent blend range

K428's native BGRA8/XR10 controls, 16 defined Store reads and isolated
live draw/blit tests passed. Its RT2 fixture failed for both output
formats through both read routes. Its first color mismatch was zero,
but the raw R32Float words were never sampled. The live XR IOSurface
also contained incorrect pixels before XR conversion and scanout.
The K416-reuse failure was a separate CPU read coherency issue addressed
by K424. See the [K428 hardware report](../ui-k428-rt2-controls/hardware-result.md).

## First confirmed writer defect

The byte-reproduced K428 Gallium source populates independent blend
state for all requested attachments in `lapis_gpu_render_new2`.
The render object is zero-initialized, and the old code leaves
`pipe_blend_state.max_rt` at zero. `panfrost_create_blend_state` creates
only `max_rt + 1` entries. As a result RT2's valid write mask never
enables its blend descriptor, and `panfrost_set_batch_masks_blend`
cannot record draw writes to that slot. The clear path sets resolve
bits separately, so K428's attachment and writeback masks of `05`
were compatible with a clear-only RT2. The archived fixture's AIR
translates to a float output at `FRAG_RESULT_DATA2.x` and a coherent
fetch of `FRAG_RESULT_DATA2`. Fences attest to execution only.

The fix sets the inclusive last slot from the requested count, bounded
by the actual array, and initializes that same range. It retains
per-slot shader output and Metal write-mask gating. The offline
regression compiles the old and new setup and checks the Panfrost slot
limit for an RT2 writer, sparse and dense binding masks, RT0, and both
disabled and out-of-range slots. No global cache, store, or wait policy
changes. The new library UUID causes the existing v2 cache key to
select its own namespace; the old cache archives are preserved.

## Pixel fixture

Each mandatory layout runs a known CPU-uploaded two-value pattern,
zero and nonzero clear-only passes, then writer-only Store passes in
two quadrants. Raw R32Float words must match exactly. The upload checks
both raw transfer and separate-pass red-lane sampling before results
from rendered textures are interpreted. A separate fresh pass tests
same-pass fetch into BGRA8 or XR10. Results continue across layouts
and stages so one failure cannot mask the others.

| Layout | Purpose |
|---|---|
| RT0 only, R32Float | Single-target scalar writer and format control |
| RT0 and RT2 | Reproduce K428's missing-RT1 layout |
| RT0, RGBA16Float RT1 and RT2 | Exercise the dense layout used by the compositor |
| RT2 alone | Optional capability probe. LAPIS pass entry requires RT0; failure here does not establish an RT2 pixel defect. |

Clear values are raw `00000000` or `3e800000` outside the drawn
quadrant; writer output is `3f000000` inside it. Logged stage, slot,
format, texture, command-buffer pointer and uptime bracket identify
submissions. Where the existing diagnostic selects an imported color
target, join the in-bracket commit with draw resources, attachment masks,
group and sequence. Private RT0-only passes have the fixture's raw
read but are outside that existing IOSurface trace gate. The two
upload values are also calibrated via separate-pass sampling. The
same-pass fetch expectation is a colored quadrant on black.

Reference interpretation:

- If raw upload or sampling calibration fails, first repair that
  observer before using its later results.
- If raw clear passes and writer-only fails, inspect the shader write
  and per-target blend selection before changing texture sampling.
- If writer-only raw passes but separate sampling fails after a passing
  sampling calibration, inspect the stored resource's sampler view.
- If writer-only raw and separate sample pass but fetch fails, compare
  same-pass lowering, tile attachment reads and the color-0 draw.
- If the diagnostics pass and live XR still fails, trace exact
  CoreAnimation producer and consumer pipelines. RT2 suppression was
  confirmed in the old code, but a complete fix to the live compositor
  requires observing the unlock and Home/Settings pixels on the device.

## Build and verification

Run from the repository root with the local artifacts recorded in the
K428 handover. Supply a new private output directory.

```sh
D=device/experiments/ui-k429-r32float
O=$(mktemp -d "$PWD/artifacts/.gpu-k429-r32float-build.XXXXXX")
bash "$D/build.sh" "$O"
python3 "$D/build-gallium.py" "$O/gallium"
cc -std=c11 -Wall -Wextra -Werror -pedantic "$D/test-oracle.c" -o "$O/test-oracle"
"$O/test-oracle"
python3 "$D/test-blend-range.py" artifacts/.gpu-shader-cache-k422/lapis_target.c "$O/gallium/lapis_target.c"
PYTHONDONTWRITEBYTECODE=1 python3 "$D/package.py" "$O"
(cd "$O" && sha256sum -c SHA256SUMS)
```

The package verifies the APFS inventory and a byte-exact reconstruction
of the K428 payload before building the replacement. The only changed
entries are the signed test executable and Gallium library. The kernel,
ADT configuration, boot arguments, production Metal adapter, modem and
Android tail come from the verified K428 build. No proprietary binaries,
private captures or stock partitions are tracked here.

The locally verified 64 MiB image SHA-256 is
`a99a16a8a2f7f2e0e018766adeb19235311592c2adea9d714ae73b66b080ec0e`.
The host oracle, extracted blend test, AIR assembly and AIR-to-NIR
checks passed. The K428 log parser, trace join and child supervisor
regressions passed, along with the cache key, IOSurface lock,
coverage-culling, pass-boundary, late-update and shader-wait tests.
Hardware results for K429 are pending.

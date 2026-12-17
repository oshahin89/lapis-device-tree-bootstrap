# K435 hardware result and K436 decision

Physical test: after about five minutes the Lock Screen remained very dim,
with apparent Apple-logo / Lock Screen alternation during the attempted unlock.
No usable Home Screen appeared. The fresh, unwrapped SWEETLOG was saved
locally: 4,198,400 bytes total, 3,538,011 payload bytes, 500 flushes. Stock
boot_a was restored and its independent full 64 MiB SHA-256 readback matched
93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90.
Android OS4.0.11.0.XPPMIXM was fully booted on _a; SIM reported loaded.
No modem, persistent cache or unrelated partition writes.

## All nine processes

All nine recorded BEGIN and EXIT. No isolated signal or timeout.

| Process | Exit | Pixel validation |
|---|---:|---|
| Native control | 0 | BGRA8 and XR10, two producers/copies each; the other surface preserved |
| RT2 BGRA8 | 0 | Calibration, RT0-only and both phases of RT2-hole/dense raw, independent sample and same-pass fetch passed where applicable. Informational lone RT2 raw probe failed: 00000000 vs 3f000000. |
| RT2 XR10 | 0 | Calibration, RT0-only and both phases of RT2-hole/dense passed; fetch n/a for RT0-only. |
| Store | 0 | All 16 Store reads matched. K433 also passed; K434 BGRA8 shared Store phase 0 failed and three later reads were skipped. This fault remains intermittent. |
| Live draw | 0 | Positive control and input from the late CPU write matched. |
| Live blit | 0 | Positive control and input from the late CPU write matched. |
| Mip fetch | 1 | Uploads 3100/3200/3300 all verified; requested 0/1/2 got 3120/3120/3120 vs 3120/3220/3320, identical to K433 and K434. |
| Mip chain | 1 | For all 4 layouts final level 1 was 3020 as expected; final level 2 expected 3040, got 3020 aliased / 3320 distinct; final sample expected 3060, got 3020 aliased / 3620 distinct. Shared and split agree; original mip 0 preserved. Same as K433/K434. |
| LOD controls | 1 | CPU uploads checked all lanes; 3 of 12 cases passed. See exact matrix. |

## The twelve LOD cases

Values are RGBA16Float half-bit patterns. A pass covers every lane of the
16x16 result. Every fail below was the very first lane at pixel (0,0);
the K435 harness stopped the check there, so no interior claim can be made.

| AIR path | Texture slot | Sampler | LOD | Expected | Actual |
|---|---:|---|---:|---:|---:|
| Runtime integer fetch | 0 | Default | 0 | 3000 | 3000 |
| Runtime integer fetch | 0 | Default | 1 | 3400 | 3000 |
| Runtime integer fetch | 0 | Default | 2 | 3800 | 3000 |
| Runtime integer fetch | 1 | Default | 1 | 3400 | 3000 |
| Runtime integer fetch | 1 | Default | 2 | 3800 | 3000 |
| Runtime integer fetch | 0 | Explicit nearest mip [0,2] | 1 | 3400 | 3400 |
| Runtime integer fetch | 0 | Explicit nearest mip [0,2] | 2 | 3800 | 3800 |
| Constant filtered | 0 | QuartzCore-style inline nearest mip | 1 | 3400 | 2c00 |
| Runtime filtered | 0 | Same inline nearest mip | 0 | 3000 | 2800 |
| Runtime filtered | 0 | Same inline nearest mip | 1 | 3400 | 2c00 |
| Runtime filtered | 0 | Same inline nearest mip | 2 | 3800 | 3000 |
| Runtime filtered | 0 | Same inline state with linear mip | 1.5 | 3600 | 2e00 |

The same slot-0 integer shader succeeds with the permissive sampler, without
changing the texture, AIR, shader binary, or LOD source. Slot 1 with the
default sampler acts like slot 0; slot 1 with a permissive sampler was not
tested. The archived Gallium default sampler leaves min/max LOD zero-initialized
and selects MIPFILTER_NONE; the permissive control changes the mip filter
and range as a bundle. This strongly implicates fallback sampler state for mip
selection, not a missing integer LOD operand. It does not yet isolate clamp
versus filter independently and is not a universal sampler fix.

In the normalized filtered experiment the selected mip changes and the
1.5 blend gives the midpoint, each scaled by exactly 1/4 at the corner.
This is consistent with distinct level selection/linear blending, *not* the
integer fallback to mip 0. Offline compiled NIR loads integer pixel
coordinates and samples at pixel/16, so the first coordinate is (0,0).
The inline AIR word has U/V clamp-to-zero, linear image filtering and
normalized coordinates. At (0,0) bilinear sampling averages three border
taps and one texel; exact predictions are 2800/2c00/3000/2e00. The first
pixel exposes a bad test expectation, not evidence that live QuartzCore
filtered LOD is broken. We have not validated its live coordinates or
GPU-produced mip resources. No compiler or production sampler change.

## Unlock, apparent Apple logo, and dim framebuffer

- Both kernel banners precede userspace and there is one root-switch sequence,
  not a second boot sequence during the touch window. SpringBoard stayed PID
  34 across the process snapshots and hangdumps; BackBoard retained PID 38 in
  framebuffer/Metal records. Two duplicate Wi-Fi client termination callbacks
  precede the unlock attempt and are not evidence of a process exit (same
  SpringBoard PID afterward). There are other userspace crashes, e.g.
  suggestd PID 107 with SIGABRT, but no matching SpringBoard/BackBoard exit,
  respawn, panic or watchdog during the transition in this capture.
- UIKit saw Cover Sheet interaction at 107.351–107.825 s and later touched the
  actual SBDockView/SBHomeScreenView hierarchy at 186.510 s. No claim of a
  visible or authenticated unlock follows from this. At 107.407 s swap 200
  already used recurring XR tag c59b3221 on SID 1. A command completed with
  fence 1/result 0 at 186.520 s, roughly 10 ms after Home hit-testing.
  The detailed same-frame trace stops earlier and cannot tie that later
  gesture to a specific presented image.
- The 3,823 bounded command summaries all report fence 1, result 0, no
  failures or omitted draws; 91 detailed submit results and 201 swap-wait
  records also report 0. Startup AS2 self-test fault and later nonfatal 858
  precede the touch; no correlated fatal fault. Initial VBUS unplugged,
  later connected at 278.367 s, not centered on the first gesture.
- XR producer tags c59b3221 (SID 1, 168 samples) and 7c478916 (SID 4, 146)
  recurrently reached the presenter; strict matches at swaps 104/285/328.
  All 87 valid scoped cache pairs were equal. The sampled output alternated
  a sparse centered pattern (115 of 13,104 nonblack, center ff030303) with a
  broader dark pattern (6,330 nonblack, center ff020101); the sparse pattern
  resembles the earlier boot presentation by sample distribution, but the
  actual Apple logo was not positively identified. XR10 already has the
  near-black center before conversion. DCS reported a programmed level
  reaching 3351, not optical brightness. The evidence favors old/incorrect
  compositor frames reaching scanout rather than reboot, display-brightness
  control, or stale CPU reads as the primary cause. It does not identify
  the owning live layer/pass or prove exactly when the visible logo appeared.

## K436: paired centered/corner control, not a renderer fix

Keep all nine processes and all K435 cases. Add five matched filtered cases
changing only test shader coordinates to (pixel + 0.5)/16, and record the
first, middle and last pixels of both controls before the all-lanes assertion.
The prediction is that the existing quarter-weight corner remains while
the centered cases return 3400; 3000/3400/3800; 3600. If center values are
already correct in original and centered controls, do not patch filtered
LOD. Next match the live compositor pass to its attachment, sample regions
and sequence, and test GPU-produced mips with the centered oracle if its
resource dependencies justify that. If the centered cases still fail,
separate coordinate offsets/address mode from producer or sampler state.
No further hardware write was made; stock remains in place.

Local build and native Valhall v11 disassembly checks passed; the added
shaders retain explicit TEX_SINGLE and include the 0.5 position offset.
The package preserved all 96 APFS entries except /bin/lapis_content_test;
kernel, ADT, boot arguments, Gallium, Metal adapter and Android tail match
the baseline. K436 image SHA-256:
2b645108399d37942600a04cf7abeb1c302ca67c64d99cde4656d5ad1b787159.
This candidate has not been flashed or tested on hardware.

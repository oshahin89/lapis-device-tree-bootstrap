# K434 hardware capture

The complete 4,198,400-byte SWEETLOG was preserved locally, not published:
3,088,251 payload bytes, 446 flushes, unwrapped. K434 is identified by the
archived image and full pre-restore boot hash
22634ebef562a80d29e7f1f1f90e3b10434862c7f147a5e7ede2b77be9b03ac2.
Stock boot_a was restored and the complete 64 MiB readback matched the
original backup SHA-256. Android booted on _a and reported the SIM loaded.
No shader-cache or modem configuration writes were performed.

| Isolated process | Exit | Pixel result |
|---|---:|---|
| Native control | 0 | Nonzero BGRA8 and XR10 passed |
| RT2 BGRA8 | 0 | RT0-only and RT2 hole/dense controls passed; informational lone-RT2 raw probe returned zero instead of 3f000000 |
| RT2 XR10 | 0 | RT0-only and RT2 hole/dense controls passed |
| Store | 1 | 12/16 passed; same-buffer BGRA8 read 1 was zero vs 80, unchanged after scoped invalidate/GPU copy; other three reads in that case were skipped |
| Live draw | 0 | Positive and late-write comparisons matched |
| Live blit | 0 | Positive and late-write comparisons matched |
| Mip fetch | 1 | All CPU uploads validated; first rotated half lane by requested level: 3120, 3120, 3120 vs 3120, 3220, 3320 |
| Mip chain | 1 | Level 1 correct (3020). Level 2 expected 3040, got 3020 aliased / 3320 distinct. Final read expected 3060, got 3020 aliased / 3620 distinct. Shared and split cases agreed; mip 0 remained intact. |

No process signals or timeouts. The native integer-LOD compiler variant
changed the generated instruction sequence but did not change the on-device
pixels relative to K433. Do not promote it. The duplicate same-buffer BGRA8
Store failure predates K434; absence of a CPU/GPU-copy difference does not by
itself identify the first incorrect draw.

Visible UI: user observed dim, flickering and frozen Lock Screen. One initial
power record reported VBUS unplugged/discharging; no later charger edge
was captured. Panel DCS level reached 3541 (programmed level, not measured
luminance). The trace contained 2,060 successful command completion records
with no logged omissions in those records. SID 1/3 producer hashes repeatedly
returned 305c3e29/f3221845 (96/95 occurrences); sample matches were joined at
swaps 91, 104, 122 and 126. All 69 paired scoped presenter cache samples were
unchanged. The trace join produced 112 joined swaps and UIKit logged Home/dock
input despite no visual transition. These observations put the stale pixel
evidence at or before IOSurface presentation; they do not establish the first
incorrect upstream pass. Neither integer mip fetch nor the Store defect is
yet established as the cause of the compositor freeze.

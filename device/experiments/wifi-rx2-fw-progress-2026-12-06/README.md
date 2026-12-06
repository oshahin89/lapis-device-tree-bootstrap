# RX2 credits and firmware log producer, December 6, 2026

## What the previous hardware captures already show

Recovered the pre-dispatch RX2 indices from both private pstore
captures, without exporting any payloads. In the eight-slot shim
ring, CIDX is the last slot returned by the host and DIDX is
the device index. Model credit is (CIDX - DIDX) modulo 8.

| Variant | CIDX | DIDX | Model credit | Initial DDONE | New RX2 slots in window |
| --- | ---: | ---: | ---: | ---: | ---: |
| Idle | 5 | 7 | 6 | 0x40 | 6 |
| Passive channel 6 | 6 | 0 | 6 | 0x80 | 0 |

The early DIDX samples agree with those starting indices. Idle
then advanced by six slots (wrapping 7 to 5) and acquired six
new DDONE bits; the passive run never moved DIDX or its DDONE
mask. The ring was not nominally full at the start of either run.
This is an index-derived estimate, not a hardware credit counter,
and does not rule out downstream backpressure or a stall after
submission. Earlier stock register snapshots did not establish
active stock credits, so do not compare to their zero readbacks.

## Next matched observation, not flashed

At the existing pre-dispatch and 25/100/350/1000 ms post-resume
checkpoints, both images read the RX2 count, CIDX, DIDX and the
known guarded primary firmware log's producer and consumer
cursors. No IRQ ACK, register writes, cursor changes, payload
reads, timing changes to the scan request, or new RF policy.
The helper validates the 8-slot indices, aperture and log
metadata before using them. Samples are sequential and a
cursor change means logging activity, not an emitted scan event;
a steady cursor is not proof the firmware CPU stopped.

The option-off Images matched both hardware-tested predecessors
byte-for-byte. A host mock verified valid credit, invalid count,
aperture skip, and cursor-wrap arithmetic. Both new images were
pack-verified with original Android fallback. The patch is
relative to the already applied passive-profile and early-RX2
patches in matching scratch source; exact flags are saved with
the private artifacts. Start with idle and check stock recovery
before the passive variant.

- `artifacts/.wifi-rx2-fw-progress.KSaylF/wifi-rx2-fw-progress-idle.img`: `b2e0fd44b70f0169e0f522b9173d87de010ae31020d35d0f91c50e06dd3a9c3d`
- `artifacts/.wifi-rx2-fw-progress.KSaylF/wifi-rx2-fw-progress-passive.img`: `58d0f7722ecdd3ff18f3054c1381fa5c0aba5df3d7bbbcb062855deda668aa41`

## Idle control on hardware

[Sanitized capture](../../captures/lapis_wifi_rx2_fw_progress_idle_2026-12-06.txt).
Calibration and seven capability checkpoints passed, CID 0x03 was
not submitted, and BSS resume completed TX. DIDX advanced from
0 to 6 while CIDX stayed at 6; six new RX2 slots completed and the
delayed 0x8a reply matched with 25 elements.

In all five samples, the primary log producer stayed at 0x6940
and consumer at 0x694b. The raw modulo gap is 0x1fff5, not
validated physical occupancy or loss. In particular, unchanged
primary cursors coexist with demonstrable firmware responses on
RX2 and cannot be used alone as a generic firmware-liveness test.
The matched passive variant can test real RX2 credit during
the failing interval even if the log cursors also stay static.

Stock boot_a was restored and hash-verified, Android completed
boot, and Wi-Fi was enabled. The passive variant remains pending.

## Matched passive channel-6 scan on hardware

[Sanitized capture](../../captures/lapis_wifi_rx2_fw_progress_passive_2026-12-06.txt).
Calibration and seven capability checks passed; scan and BSS resume
retired on TX. Before dispatch and at all four checkpoints through
1000 ms of the post-resume window, RX2 had count 8, CIDX 6 and
DIDX 0: six index-derived credits remained offered. The DDONE mask
remained 0x80. There were no new RX descriptors in the full window,
no late SCAN_DONE, and no matched response to the delayed 0x8a
despite its TX retirement.

The primary producer/consumer remained 0x1b0b0/0x1b0bb; the modulo
gap was again 0x1fff5, as in the responsive idle control. This
comparison does not distinguish the cases through the logger and
does not support RX2's host ring being full during the sampled
interval as the explanation. It still permits a firmware dispatch
or downstream controller/route issue. Look for independent stock
command/event evidence around scan dispatch before changing the
ring size, moving any logger cursor, or increasing the timeout.

Stock boot_a was restored and hash-verified, Android completed
boot, and Wi-Fi was enabled.

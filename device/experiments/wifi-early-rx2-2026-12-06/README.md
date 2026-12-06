# Matched early RX2 snapshots, December 6, 2026

Following the [stock comparison](../wifi-fresh-passive-2026-12-06/stock-dispatch-comparison.md),
both builds capture the hardware RX2 device index (DIDX), raw
interrupt status (INT_STA) and RX2 descriptors marked complete
in host DMA memory (DDONE mask). There is one pre-dispatch
snapshot, then four at approximately 25, 100, 350 and 1000 ms
**from entry to the RX observation window, after the BSS 0 resume**.
The pstore marker contains the actual elapsed ms. The readings
are sequential, not atomic. A stalled MMIO read can still prevent
a clean return; there are markers before each step.

Both variants retain fresh PHY calibration, BSS resume, the full
15-second observation and the delayed capability query. Only the
passive channel-6 variant sends CID 0x03. The added diagnostics are
read-only: no new DMA-ring, interrupt or RF register writes, no
payloads or network addresses recorded. Compare the baseline and
later DIDX/mask pairs; the raw interrupt can be latched from other
work and cannot by itself identify a new RX completion.

The options-off raw Images matched the previously tested passive
and idle builds byte-for-byte. A host mock checked the two MMIO
read addresses, their order, the RX2-only mask and the actual time
field. Both new images were pack-verified with the original Android
fallback. Start with the idle positive control and verify recovery
before the passive scan. Neither image has been flashed.

The patch is relative to the isolated shim with the earlier
`passive-profile.patch` applied. Apply both with
`git apply --unidiff-zero` in matching scratch source; use the
private inputs and flags from the corresponding earlier images
plus `-DLAPIS_WIFI_FRESH_PASSIVE_PROFILE -DLAPIS_WIFI_EARLY_RX2_PAIR`.

- `artifacts/.wifi-early-rx2.svm7Un/wifi-early-rx2-idle.img`: `dd759f550da1e17583eae9b6dbfee0c49b72921ae37971e5edf62044462fa076`
- `artifacts/.wifi-early-rx2.svm7Un/wifi-early-rx2-passive.img`: `e1e89e38c4aca74af279a0109d5a815735eb5e2e2a45739f79ff399b66b14589`

## Idle control on hardware

[Sanitized capture](../../captures/lapis_wifi_early_rx2_idle_2026-12-06.txt).
No CID 0x03 was submitted. The pre-dispatch DIDX was 7, DDONE
mask 0x40 and INT_STA 0. By the first post-resume sample (25 ms
into the observation window) DIDX had wrapped to 5, with DDONE
mask 0xdf and INT_STA 0x08000004. The same readings were retained
at 100, 350 and 1000 ms. The whole-window bitmap showed six new
RX2 completions. The delayed capability query matched with 25
elements. This verifies index and descriptor progress can both
be observed in the idle control; raw IRQ status alone does not
attribute either a packet or its arrival time.

Stock boot_a was restored and hash-verified. Android completed
boot and Wi-Fi was enabled. The matched passive scan is pending.

## Matched passive scan on hardware

[Sanitized capture](../../captures/lapis_wifi_early_rx2_passive_2026-12-06.txt).
Fresh calibration and seven setup queries passed. The channel-6
passive scan and BSS resume retired on TX. RX2 DIDX stayed at 0
and DDONE stayed at 0x80 through all four early samples, relative
to this run's own baseline. INT_STA changed from 0 to 0x08000000
(TX bit only, without the RX2 bit seen in the no-scan control).
The full window saw no newly completed RX descriptor, and the
later capability query retired on TX but had no matching reply
nor late SCAN_DONE.

Unlike the no-scan control, there was no observed device-index
progress without matching host descriptor completion. This
narrows the failure to at or upstream of RX2 progress, not a
parser missing a completed frame. It does not by itself distinguish
firmware emission from RX ring credit or controller backpressure.
The next comparison should check stock RX event-ring credit and
producer state around dispatch without changing masks, RF or scan
timing. Stock boot_a was restored and hash-verified, Android
completed boot and Wi-Fi was enabled.

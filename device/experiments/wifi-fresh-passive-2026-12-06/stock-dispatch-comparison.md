# Stock versus shim after scan dispatch, December 6, 2026

[New Android timing](../../captures/lapis_wifi_stock_dispatch_timing_2026-12-06.txt).
Two ordinary stock scans reached the completion handler 337 ms and
2,595 ms after the stock `halWpdmaWriteCmd` entry. That entry is not
the exact hardware doorbell and does not prove TX retirement. The
second capture verified the module, boot image, unchanged boot ID,
live Wi-Fi and removal of the temporary hooks. No stock firmware
image, preferences, or network packets were modified or exported.
The first trace's IRQ classification failed; the second recorded
zero INT_STA writes at the selected hook, which is not proof that
the hardware did not assert an IRQ or that the driver did not ACK it
via another path.

The older stock [IRQ trace](../../captures/lapis_wifi_stock_irq_ownership_2026-12-03.txt)
recorded the first selected command-TX and RX2 acknowledgments
about 7.8 and 89 ms after the command was queued, and the
SCAN_DONE event about 2.41 seconds later. The early RX2 IRQ bit
does not identify a packet type. A separate stock
[RX-path trace](../../captures/lapis_wifi_stock_rx_path_2026-12-03.txt)
recorded event 0x0d on the event RX service, 2.216 seconds from
queue entry. Do not align times across those different runs as
if they were from one trace.

In the matched December 6 shim runs, directed and passive scan TX
retired and the BSS resume retired, yet there were zero new RX
descriptor completions in the 15-second window and no reply to the
subsequent 0x8a. The no-scan control saw six RX2 completions and
the 25-element reply. All three already had one occupied RX2 slot
before the window. The passive scan PC changed between samples,
so this is evidence that the RX/event path went silent, not proof
that the WM CPU stopped. The stock completion appears before
software parsing is relevant to the comparison: the shim has no
new DMA descriptor for the parser to inspect.

Next separate hardware ring progress from the host descriptor
view. Aim to capture the same early interval on both paths and
sample RX2 DIDX, RX2 DDONE and documented INT_STA readbacks at
bounded post-TX checkpoints, for example 25, 100 and 350 ms. Do
not change masks, ownership, IRQ acknowledgment or RF parameters
on this diagnostic. If DIDX advances but DDONE does not, audit
descriptor visibility and addressing; if neither advances,
look upstream at firmware-to-WFDMA event production. Existing
captures do not yet settle that distinction.

# Stock runtime scan command order, December 6, 2026

[Sanitized capture](../../captures/lapis_wifi_stock_runtime_command_order_2026-12-06.txt).
Two ordinary scans on connected stock Android completed in 2797.7
and 360.3 ms from the stock HAL command-write entry. In each run
the only observed commands between CID 0x03 and the completion
handler were CID 0x7e, 0x85 and 0x82. A separate 12-second idle
window with zero scan requests and zero scan completions showed
the same ordered trio eight times. The data does not support
replaying the trio as scan-specific setup. One scan had a link
quality query 3.8 ms before dispatch; the other had no command
in the 300 ms pre-window.

Xiaomi's [command ID table](https://github.com/MiCode/MTK_kernel_modules/blob/lapis-v-oss/connectivity/wlan/core/gen4-mt79xx/include/wsys_cmd_handler_fw.h#L295-L306)
labels the trio performance indication, station statistics query,
and general statistics query. The [scan implementation](https://github.com/MiCode/MTK_kernel_modules/blob/lapis-v-oss/connectivity/wlan/core/gen4-mt79xx/mgmt/scan_fsm.c#L386-L394)
also marks SCAN_REQ_V2 as not requesting a command-level response;
SCAN_DONE is a distinct event. Hook timestamps describe an entry
to the write path and the completion handler, not exact firmware
start and end times.

Neither runtime scan showed CID 0x58 in the measured window.
The older `lapis_wifi_stock_policy_fields_2026-12-03.txt` recorded
suspend/resume around a Wi-Fi initialization transition; that timing
is not universal. The older no-resume test omitted only the post-
dispatch resume. A clean follow-up should start with the same fresh
PHY calibration and omit **both** notifications as one policy
variation while retaining correct DMA slot mapping, matching
unrelated sequence numbers, and the same passive scan. Do not
inject unrelated telemetry or change RF settings.

The original boot and module checks passed. Android did not reboot,
Wi-Fi remained up, tracing hooks were removed, and nothing was
flashed. No addresses, networks, or packet payloads were captured.

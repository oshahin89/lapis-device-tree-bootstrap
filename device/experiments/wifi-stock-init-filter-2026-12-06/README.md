# Audit of the missing stock RX packet filter, December 6, 2026

The [older startup command trace](../../captures/lapis_wifi_stock_command_order_2026-12-03.txt)
observed the 132-byte CID 0x0a command before BSS activation and
the first scan. The shim has no equivalent 0x0a setup command.
This is a candidate initialization difference, not an explanation
for all missing command replies. Do not infer a mask from the
command ID or replay a stock initialization batch.

Xiaomi's [filter setter](https://github.com/MiCode/MTK_kernel_modules/blob/lapis-v-oss/connectivity/wlan/core/gen4-mt79xx/common/wlan_oid.c#L8138-L8171)
may adjust the multicast bits before submitting the command.
The [payload layout](https://github.com/MiCode/MTK_kernel_modules/blob/lapis-v-oss/connectivity/wlan/core/gen4-mt79xx/include/nic_cmd_event.h#L748-L751)
contains a 32-bit filter and 64 reserved bytes. Disassembly of
the exact installed module confirms CID 0x0a, 68-byte payload,
and x22 pointing at the final filter at wlanoidSetPacketFilter+0x98.
The packaged trace reads only that scalar and selected command
metadata. It does not read reserved bytes, packet payloads,
network names, network addresses or firmware memory.

The verified [normal stock scan](../../captures/lapis_wifi_stock_runtime_filter_2026-12-06.txt)
completed in 2367 ms with no new filter call or TX. This does not
rule out the filter having been set earlier. Android stayed on
the same boot, Wi-Fi stayed up and all temporary hooks were
removed. The existing Android log did not disclose a usable
mask. No firmware write or flash took place.

The next stock measurement requires a short Wi-Fi off/on cycle,
only with approval. Run the guarded script with `--cycle`
on the verified stock build, confirm reconnect and trace cleanup,
and capture the final mask and order through the first successful
scan before considering a one-variable shim test. The default
`--scan` never toggles Wi-Fi; it was exercised here.

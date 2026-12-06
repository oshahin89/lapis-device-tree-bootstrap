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

## Stock Wi-Fi restart measurement

[Sanitized capture](../../captures/lapis_wifi_stock_init_filter_2026-12-06.txt).
The owner approved one short off/on cycle. Two scans completed.
Four CID 0x0a writes were observed before the first CID 0x03,
but none passed through the instrumented setter location and
therefore their mask values are unknown. The watched setter ran
four times 2.7–3.8 ms after the first scan dispatch, always with
mask 0x0000000a and length 68. Each was followed by a matching
CID 0x0a write. The first scan completed about 1.53 seconds after
dispatch. The later ordinary scan completed with no nearby filter
update. Stock module and boot digests matched, Android did not
reboot, the temporary hooks were removed, and Wi-Fi reconnected.

Do not assume the observed post-dispatch value duplicates the
unobserved startup values. Before using a filter-only shim probe,
identify the earlier producer or capture its scalar safely at a
verified submit point. No live network address or payload was read,
and no image was flashed.

## Second filter submitter identified

The installed module has two independently verified calls sending
CID 0x0a with 68 bytes. The first hook covered the helper path at
`wlanoidSetPacketFilter+0x98` (final mask pointed to by x22).
At `wlanoidSetCurrentPacketFilter+0x15c`, the optimized OID path
sets x8 to SP+0x20, writes the adjusted mask to that slot and
passes a 68-byte payload through the same sender. The original
hook cannot see this second path.

The trace now labels both sites separately and counts setter calls
and HAL filter TX entries before the first scan. An ordinary connected
scan verified both hooks could be armed and removed and completed
in 2414.3 ms; no filter call or TX was expected or observed in that
run. The phone did not reboot or drop Wi-Fi. This does not yet
prove which site supplied the earlier startup values or that the
two known sites cover all possible producers. Compare the pre-scan
call and TX counts during a separately approved Wi-Fi cycle;
report gaps rather than guessing the unobserved values.

## Confirmed pre-scan masks

[Sanitized capture](../../captures/lapis_wifi_stock_init_filter_dual_2026-12-06.txt).
All four pre-scan filter calls came through the newly covered OID
path and had corresponding CID 0x0a HAL write entries: 0x0c three
times near startup, then 0x0a about 19 ms before the first CID 0x03
and immediately before the observed BSS command. The first scan
completed about 1.60 seconds after dispatch. Its earlier logged
0x0a helper writes recurred after dispatch; the OID path also
submitted 0x0e once. Later the filter switched back to 0x0c, and
the second scan completed about 2.33 seconds after dispatch
with no nearby filter update.

This establishes the actual scalar, not whether the first scan
requires it. For a single-variable shim comparison, a reasonable
candidate is one normal CID 0x0a with mask 0x0000000a and only
zeroed reserved bytes, before BSS activation on the existing
no-notify passive baseline. Do not reproduce all toggles or call
them regulatory settings. Preserve the unchanged scan payload
and verify accepted TX slots and the same delayed query before
drawing a conclusion.

No reboot or image write occurred. The trace hooks were removed
and Android Wi-Fi was verified connected.

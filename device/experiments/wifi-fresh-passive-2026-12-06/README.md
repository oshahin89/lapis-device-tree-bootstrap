# Fresh-calibration passive scan comparison, December 6, 2026

Read the latest local hardware records before resuming: the matched
15-second scan and idle runs in the port plan already supersede the
December 3 send-only checkpoint. The scan and BSS resume TX descriptors
completed. The delayed 0x8a replied with 25 TLVs without CID 0x03, but
did not reply after CID 0x03. This is not evidence of an accepted or
completed scan.

The new variant preserves fresh PHY calibration, the CID, BSS resume,
15-second RX window, and delayed capability query. It substitutes the
existing passive one-channel request profile (2.4 GHz channel 6, 180 ms
dwell, no directed SSID, no active probe or scan-address flag). This is
a request-profile comparison; it does not isolate individual fields.

The patch was built in an isolated copy, not applied to the working
shim. Apply with `git apply --unidiff-zero` in a matching scratch
checkout and add `-DLAPIS_WIFI_FRESH_PASSIVE_PROFILE` to the exact
flags from the prior post-cap build, preserving its private inputs.
The rebuilt control matched the prior Image byte-for-byte when the
later diagnostic log wording was normalized. The variant includes
its unique passive-profile banner and a pack-verified stock fallback.

Image: `artifacts/.wifi-fresh-passive.cqPX4y/wifi-fresh-passive.img`
SHA-256: `b466dfacb4390c2abc32f6e1ce8d87366a04c1ca622200cfd95695f197acf3b5`.

No phone write was performed. ADB read-only preflight confirmed
Lapis / OS4.0.11.0.XPPMIXM / slot A, with Android boot completed.
The current boot_a matches the latest idle-cap diagnostic image,
not the verified stock image. Confirm a stock restore and verify
its partition digest before attempting this new probe.

## Hardware result

Stock was restored and hash-verified before the test, then the
temporary probe was installed and ran once. Its unique passive
profile marker and successful calibration (result 0x81) were
present. Seven setup queries matched. The scan and BSS resume
completed TX; no new RX descriptor completed in the scan window.
The delayed 0x8a query completed TX but produced no matching reply
or late SCAN_DONE. WM PC changed across the sampled points; this
does not imply successful firmware scan execution.

Changing this directed active-profile comparison to passive channel
6 did not restore RX or a capability reply. These particular active
probe/SSID/channel-list fields are not required to reproduce the
symptom. Keep the matched idle control and look for the first stock
versus shim divergence after dispatch rather than extending the wait.

Stock boot_a was restored again and hash-verified after the probe.
Android completed boot and Wi-Fi was enabled; association was not
verified. [Sanitized capture](../../captures/lapis_wifi_fresh_passive_2026-12-06.txt).

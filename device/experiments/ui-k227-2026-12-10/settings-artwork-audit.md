# Settings row artwork: distinguish file presence from lookup output

With k227 CPU compositing, the status bar became visible and the operator
observed no freeze. The Bluetooth and Battery icons inside Settings
were still missing. Do not use this finding to diagnose the GPU hang.

## Read-only checks

- Verified that the installed iosroot system region (first 5,853,650,944
  bytes, excluding the separate data and log areas) equals the local
  system27-k148 APFS image by SHA-256.
- The audit compares nine resources directly from that APFS image with
  the donor tree. All match: Preferences catalog and sidebar manifest,
  BatteryUsageUI catalog, BluetoothSettings metadata, two SFSymbols
  catalogs and their CoreServices links, and IconFoundation catalog.
- The installed Preferences executable contains the exact identifiers
  com.apple.graphic-icon.battery, com.apple.graphic-icon.bluetooth and
  com.apple.graphic-icon.wifi. Stock BatteryUsageUI also references
  the battery identifier. These are references, not proof that a
  rendition was found or rendered. Use Wi-Fi as a comparator only
  after confirming that its row icon is visible under the same traits.
- A plain identifier search over candidate loose catalogs did not
  locate these qualified identifiers; encoded tables, indirection or
  a different provider are possible. Symbol entries like bluetooth.app
  are not proof that the matching Settings graphic exists.
- The retained k227 log shows iconservicesagent using MiniIOSurface,
  but does not associate those allocations with any of these names
  or say whether a nonblank render was returned.

## Next diagnostic

Keep k227 and its CPU renderer as the baseline. In the Preferences
icon request path log the exact descriptor, chosen provider/trait,
and whether the response is nil, nonempty, or fully transparent (no
private app images, just size/coverage). Compare the two missing
entries against a visible row under the same appearance. A lookup
failure focuses work on the provider or rendition. A nonempty result
moves the check to tint, masking or composition in the row. No reason
to replace the audited resource bundles or copy the whole IPSW.
No flash, reboot, or change to the handset in this audit.

Run the read-only host check with:

    PYTHONDONTWRITEBYTECODE=1 python3 device/experiments/ui-k227-2026-12-10/audit_settings_assets.py \
      ~/ios27/system27-k148.apfs ~/ios27/image-tree-full

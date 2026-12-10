# k227 hardware: no freeze observed; two different icon outcomes

The operator reached Home and Settings with no freeze on the CPU control.
Status-bar icons were now visible. The Bluetooth and Battery **row
icons within the Settings page** still were not visible. These are not
the same UI elements as the status-bar glyphs.

Android returned on slot a, with a fresh Android boot ID, verified k227
boot image and advanced SWEETLOG. Retrieved all 4,194,304 bytes of ring
data plus its 4 KiB header read-only. The writer had recorded 4,459,484
bytes in 738 flushes, so the oldest 265,180 bytes had already been
overwritten. Analyzed all 70,119 retained lines in chronological order.

* 5,395 matched display samples from 60.743 to 785.519 seconds, with
  1,213 distinct input fingerprints overall; content changes also
  occurred in the final sampling windows. No nonzero XR fingerprints
  and no matching Metal command-buffer completion records in the
  retained trace, consistent with the verified metal=0 control.
  The GPU can still initialize; this is not a hardware power-off test.
* 2,834 of 2,839 logged unique touch posts matched delivery by the
  bridge. Settings activity is visible in the retained trace.
* No matching icon/asset-load failure specifically identifies the
  missing Settings rows. A CoreUI SVG stack in SpringBoard does not
  identify these icons. Local donor image includes Preferences and
  BatteryUsageUI asset catalogs; this says nothing yet about specific
  rendition presence, installed bytes, or successful lookup.

Compared with k226 (141 s of unchanged source samples), this single
controlled run implicates the GPU compositor route in the observed
freeze and the missing status-bar art, not necessarily the same defect
within that route. Keep k227 as a comparison baseline. Separately trace
how Preferences loads the missing row artwork (name, bundle, selected
rendition), starting with current files, not a bulk IPSW copy. No new
flash, reboot or device write after collecting the result.

# K429 hardware result

The operator saw the Lock Screen, unlocked, swiped between Home pages,
used Settings and returned Home. Safari then showed black page content.
The visible frame froze during a later return-to-Home gesture, and
display sleep/wake did not recover it. Similar general UI freezes had
already occurred independently of Safari. K429 verifies both the RT2
fix and recovery of usable GPU-rendered UI on this boot. Sustained
stability has yet to pass.

The complete SWEETLOG has 4,095,382 payload bytes, 600 flushes and no
wrap. It was captured before restoring stock boot_a. A separate full
64 MiB readback matched the verified stock backup.

## Pixel tests

All six isolated processes exited normally with status zero. The
Store process ran all eight format × Store action × command-buffer
cases. All 16 defined Store pass-B first reads matched, including
both surface reuse phases. The four DontCare cases executed with
undefined pass-A contents. The nonzero native BGRA8 and XR10 GPU
copies, surface isolation checks and both phases of the isolated live
draw and blit passed. The K427 SIGSEGV did not recur in these isolated
processes; the original monolithic process order remains untested here.

All six required R32Float layout/format combinations calibrated the
uploaded pattern and separate texture sample, then verified exact zero
and quarter clears. The 12 writer-only phases read exact `0x3f000000`
inside the quadrant and `0x3e800000` outside. All 12 split-pass samples
and all eight sparse/dense same-pass fetch checks matched. The optional
lone RT2 probe read zero at (0,0). A pass without RT0 is outside the
current LAPIS backend's supported entry path. It is distinct from the
verified RT2 writer with RT0 present.

## Persistent freeze

- Full-buffer tags changed during responsive Home/Settings navigation.
  During Safari launch at roughly 304–307 s, source tag samples also
  changed. The last producer pixel sample is at 321.079 s when the
  190-sample cap was reached. The older kernel same-swap fingerprint
  window ended earlier. Neither observer spans the frozen gestures,
  so an exact first permanently repeated frame cannot be assigned.
- During the return gesture, around 334.5–334.8 s, BackBoard repeatedly
  rejected two packed 4-byte BGR10_XR transition surfaces because it
  required an 8-byte internal layout. That is a concrete transition
  capability defect. Earlier freezes occurred without Safari, and the
  missing import is not established as a condition of the global defect.
  An isolated conversion prototype was staged locally and excluded
  from the sustained diagnostic.
- SpringBoard processed Home gestures on the main thread after the
  return, including at 393.721 and 433.798–434.135 s, and responded to
  the power-off and power-on events. BackBoard's counters reached
  3,900 command buffers and over 129,000 draws with zero reported buffer
  errors. Framebuffer XR conversion exceeded 4,050 frames. Thus
  commands and display copying continued after the reported onset.
  These counters leave the actual late upstream/panel pixels unknown.
- The known nonfatal GPU event `0x858` recurred during the return
  gesture; successful completions continued. One much later wake
  buffer spent 1.628 s at its fence and completed successfully.
  Main memory reports during the sustained issue show 67 surfaces
  (340 MiB), with available memory rising above 1 GiB. There is no
  monotonic surface growth or general allocation failure in those
  samples. The trace has no per-allocation reuse history, so reuse and
  stale targets remain possible. Omitted pieces plateaued at 688
  while draws continued.
- Earlier K205/207 ran Home and Settings for minutes before a later
  issue, with a different kernel and graphics pair. K220 repeated two
  source tags for 2,864 frames during Home freeze without search.
  K222 reproduced a freeze while opening Settings, with 85 equal raw
  XR samples and successful same-SID fences. K226 froze before a Home
  swipe and logged 325 equal pre-conversion fingerprints. K414 had
  stable full-surface hashes even as UIKit reached Home. K429 proves
  that a normal early UI and valid RT2 are compatible with a later
  recurrence. Its expired late-pixel trace prevents claiming the
  remaining K429 freeze starts at the same pipeline stage.

## Safari, tracked independently

The historical K73 allocation fix (commit `cfcf572`) adds geometry
headroom for WebKit surfaces. The K75 MAP_JIT workaround (commit
`5693ce6`) is still active in K429 and logs interpreter fallback.
K429 also successfully allocates and shares WebKit tiles with
MobileSafari and BackBoard. K75's archived result still reports no
pages, so these historical commits do not identify the operator's
previously successful Safari build.

WebKit GPU requested Metal and the existing process allowlist denied
it. That denial alone does not prove the producer could not use a
software path. SID 10553 was sampled as zero at the Safari and
BackBoard port lookups. A later BackBoard Gallium read at 309.013 s
sampled three 4×4 BGRA regions before the XR consumer and produced
`75a104c5`, the reference FNV tag for 192 zero bytes. It was an
actual source bound to the compositor, so the observed absence of
pixels predates panel conversion. The measured regions do not
establish the entire webpage content or why WebKit produced them.
A scoped WebKit producer comparison is needed before selecting a
Safari correction. Current source/history and local artifacts have
not confirmed the reported successful build or a lost patch.

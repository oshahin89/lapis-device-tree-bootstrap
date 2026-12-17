# K423: selectively recover K205's exact Gallium renderer

This is a reversible component-only regression experiment and conditional
recovery, not a new measurement image. K205 displayed responsive Home pages
and Settings for minutes before a separate later camera/allocation episode.
Reuse its exact signed liblapis_gallium, extracted from the archived K205 boot
image and pinned by SHA-256. Preserve K422's current kernel, ADT, boot arguments
(including GPU on), Metal plugin, Android tail, modem, CPU fallback and
existing on-device content self-test. The K422 source change stays in Git.

## Regression boundaries

| Area | K205 to current comparison and implication |
| --- | --- |
| Gallium / AIR / Panfrost | K205/207 share the earlier signed graphics library. K208/K228 share a newer Gallium library; at least K228 attempted Home and still froze. Persistent NIR first appears in the K208 *actual* binary. K422's cold namespace still reproduces. No functional post-K205 Git patch changed AIR files, texture formats, blend mapping or sampler/write-mask logic in the checked Gallium source; newer trace hooks and disk cache are separate changes. Exact binary substitution also controls for changes not represented by Git in the old build. |
| Metal adapter / omitted draws | Extracted K205, K208 and the archived K228 all have identical signed Metal plugins. The later transition waits and traces differ. K420–422 observed active draws, successful logged fences and nominal writeback masks. Skipped first-use variants are real but too sparse in these logs to explain the unchanged later whole-buffer fingerprints alone. |
| Load/store, alpha, tile writeback | K403 coupled changes to clear and discard; do not treat it as a simple store test. K404 kept auxiliary attachments without recovery. Active K422 preserves those stores; logged K421 and K422 display batches report color writeback. A nominal store mask and successful fence do not verify actual tile contents. The primary-color store-only K415 package was not independently hardware-verified in the checked history. |
| Resources / ownership | Reuse causes an independent CPU read visibility failure, confirmed by the K416-reuse and K422 tests. No live same-frame control established the actual GPU content. Imported IOSurface aliases, copy paths and blend input content still need separate proof. |
| Kernel/public IOSurface / presentation | The K207 allocation change fixed observed DATA_SHARED exhaustion; no similar allocation error in K422. Source history preserved the current rendering waits and added instrumentation. Compared embedded K205/K207/K217/K228 symbols and current linked objects: lock/import/wait functions have the same compiled sizes through K228 (not proof of identity); K422 grows the display loop and present-wait for extra trace work. K422 is stable before XR conversion, but does not continuously measure scanout or isolate mask artwork. |
| CoreAnimation/root | K205/208/228 had an older SpringBoard injection library and shorter root-job list; the current modem-era root and user state differ. Current K423 intentionally keeps them so only the backend comparison changes. |

## Validation and decision

- Checked archive hashes, arm64e Mach-O, install name, dependencies and all
  current Mach-O clients on the small boot root. No required existing Gallium
  export is missing. Six trace exports are absent in K205. The current plugin
  references three of those as weak imports and checks both required trace
  pointers before entering the trace; existing test logic does not need them.
- Verified all 96 APFS entries; only liblapis_gallium.dylib was replaced. Kept
  the current packaged kernel, boot args and Android tail; layout, payload
  round-trip and image SHA passed. No stock images or user files modified.
- If behavior improves, subdivide K205→K208/current library changes on the
  same modern base and re-test Lock Screen, black flicker, icons, Home gestures
  and Settings. If it does not, backend binary rollback alone is insufficient;
  keep the newer validated source and focus on the current adapter, compositor
  and the proven CPU-visible surface read defect. Do not repeat another shader
  or scratch-copy-only flash. Old library confirmation is via boot partition
  hash, APFS manifests, and the expected absence of the current custom NIR-cache
  counters. Existing GPU regression result still required.

Image SHA-256:
`89f2ce4b3e38e7fed013c0a1c9bda94a6c2cbd87b3530baeca7286d23bff63e7`.

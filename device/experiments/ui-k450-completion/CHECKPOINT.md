# K450 resumable checkpoint

Current phase: reusable cold-cache initialization, before new image building.
Baseline local and remote main verified at
`bf4f6b44818310723ec9908a31049ff344a2a19c`. Original 13-file dirty
patch digest `b5ff0517d6b5c203a5e907d9b87c5f5dfc330854853308b89179570080f61570`.
No device operations. Current installed K449 Allocator per owner.

Exact baseline directories: `artifacts/.gpu-k449-allocator.J2L2bB`,
`artifacts/.gpu-k449-late.C0CHNF`, `artifacts/.gpu-k449-active.LIIKeM`.
Manifest: [K449](../ui-k449-provenance/ARTIFACTS.md).
Prior private decoded audit: `artifacts/.gpu-k450-audit.i49hkwj4`.
Previous tests documented at the K449 consolidated result.
Current research: actual PID1 mounts /private/var ramfs, synchronously
restores var_store (two 2 GiB slots on existing device), runs /hakios/etc/rc,
then execs Darwin launchd. K449 rc consists of the exec. rc.jobs runs
later and is unsuitable for race-free initialization. Actual Lapis
NIR + native Mesa cache directory /private/var/mobile/Library/LapisShaders,
legacy Hakios /private/var/db/hakios-metal-cache, /private/var/tmp fallback
not restored by var_store. No read-only shader seed exists in K449 ramdisk.

Next: implement/validate cache helper and startup insertion, retained
proof and compatibility checks, then build Isolated. Pending all K450
hardware artifacts. No running builds.

## Milestone 1: helper and native cache witnesses (host validated)

- All original K449 images/archives/parts checked with archived SHA256SUMS.
  Allocator kernel 5531107244611fa871c0304bc36f4e12b5899e047f1b818bd32a95d821e7190f,
  Late/Active kernel 559932ddd2212e3b5229ae95ba2346f5ce20bf6081afa57cf2b97dbcd34b4666.
  Shared K449 Gallium 1558fe7d56060395272c4c31f5ee0da83c213c33421186abae079821936317e4.
- `device/experiments/shader-cache/` implements COLD/WARM/RESTORE,
  fd-anchored transactions, strict volume/boot check, bounded retention,
  snapshot compatibility and startup stage. Host transaction + ordering
  tests passed. See README for actual ramfs/var_store constraints.
- Native cache-only Gallium rebuilt in
  `artifacts/.gpu-k450-gallium-cache.dTNycM`. Exact archived K448 raw
  relink reproduced; new signed SHA
  a5ca522db70a81063f8c71cfd20f847217b80612f2dbe54d89f091b0d453f462.
  Witnesses only, renderer code unchanged except explicit cache path
  and read-only seed guard. Prior build jHZavE stopped at missing
  function prototypes; corrected. Signed helper bound to cache-only
  Gallium at `artifacts/.gpu-k450-cache-helper-v3/cache-init` SHA
  ce6c94dfe15657e7c63c443833302e752be439ef0be8e947397f11eae5fa3eec.
  Any new shared Gallium build requires helper ABI binding again.
- Pending: native completion instrumentation and actual archived FBD
  witness, isolated A/B fixture, build/package integration and validation.
  CA first-init/fallback witness and hardware cold evidence pending.
  Cache-only Gallium/helper are private intermediate components, not
  complete hardware images. No jobs running. No device action.
- Resume using `stage-gallium.py NEW_DIR`, add the scoped native FBD
  witness (if needed), `build-gallium.py NEW_DIR`, then helper build
  bound to final signed Gallium; reuse exact archived K449 kernel
  filelists, do not modify original build dirs. Implement isolated
  scheduling before packaging. Do not mark variant complete yet.

## Milestone 2: Isolated delivered

Previous verified remote/local commit:
59b8813538dac3bd946e20df5f129140e87ba933.
Full shared Gallium artifacts/.gpu-k450-gallium-common.CxleQu,
SHA 313b9f47a45cd662490835ed797518a6bb770777931a503f91066fa5105929f0.
Exact raw relink and CSF original object verified. Superseded cache-only
intermediate retained. Native kernel artifacts/.gpu-k450-isolated-kernel.8bFioQ
and live kernel artifacts/.gpu-k450-live-kernel.uECQ82 relink verified.
Isolated staged/compiled/signed image and package:
artifacts/.gpu-k450-isolated.XIK2LJ. Original image SHA
1ac8a90fc6e27231e048cf18012120144e4c3c7ac4c949c204234651fff72eee,
gzip SHA 66c000f85660d1a5f35ce6348ce22c6da13e441daadd199a040b8e974afed657.
See ARTIFACTS.md and ISOLATED-MOBILE.md. User notified with private
workspace links after verifying each ZIP and reconstruction.
Last validation log: isolated/validation.log, native K441 regression
artifacts/.gpu-k450-native-regression.pli3gQ/retry2.log.
Actual K450 hardware and cold verification pending.
No builds running. Original installed image unchanged by Codex.
Next: implement complete passive provenance and targeted active
readback using exact archived K449 core, then compile each with
shared Gallium above and live kernel above, bind helper to exact common
Gallium SHA. Use stage-userland.py NEW_DIR passive|active COMMON_DYLIB
then archived build-staged.sh with environment in K449 build.sh,
build-helper.sh OUT/cache-init OUT/liblapis_gallium.dylib K450-Passive
or K450-Active; validate.py OUT VARIANT COMMON_DIR NATIVE_LOG; package.py
OUT VARIANT. Do not rebuild verified Isolated. Live staging prepared
relative-time selection skeleton; further phase/active instrumentation
still pending. Conditional isolated C/D and independent observer require
a repeatable hardware failure in the primary A/B.

## Milestone 3: Passive delivered

Previous verified commit 3dc9e827add223d39f94306bc677b91781ca22b7.
Passive directory artifacts/.gpu-k450-passive.Pbikll, image
aca20f609f2380864980bc0a5cd1a07d8331817a5cd6da79ac495e2ecd1ee675.
All offline gates passed; exact baseline inventory and complete ZIP
reconstruction verified and sent privately. Relative six phase windows,
writer/sample/newest records, first repeated sampled fingerprint incident
and bounded counters, read-only brightness sysctls. Old allocator and
verified common components preserved. Phase summary drop accounting uses
trylock (no render waits); actual group/stream join requires retained
native sequence evidence. Package source assertion corrected for unchanged
test; resumed staged root. Active build compiled in
artifacts/.gpu-k450-active.wkOXec but targeted readback host/oracle tests
and packaging still pending; use new directory only if changes needed.

## Milestone 4: all three variants delivered; awaiting hardware

Last verified local/remote before final documentation commit:
08b7218448aae85e7871e6da4c0be68581465d4a.
Active final directory artifacts/.gpu-k450-active.iIendI; image
95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16,
gzip df3eed49fafdd1bad208a1e34d78c3c4ab29fb7e3ad43285df2299c7d9ed7ee3.
All three have exact private SHA256SUMS and component manifest.
All private links sent directly to owner. Original K449 images, cached
compiler build inputs, partial intermediates, stock and unrelated
dirty changes preserved. No device actions performed.

Last validation: Active validation.log PASS; test-active actual
selector/mock readbacks, all 18 complete compressed maps, test-phase,
test-audit CPU oracle/retained boot ordering, actual v11 FBD pack/unpack,
native completion and original K441/K444/K448/K449 tests. Exact mobile
reconstruction shell blocks also executed and byte-for-byte verified for
all three. Prior active.wkOXec before final dependency guard preserved
as private intermediate. No running process/build.

Current phase: wait for owner to test manually and return all three
SWEETLOG files with SHA256 and physical observations. Do not build
another variant automatically. Decode with
python3 device/experiments/ui-k450-completion/audit-k450.py CAPTURE --sha256 SHA
(using actual private file and digest); inspect COLD readiness and
first persistent native/NIR lookup, compare repeated runs 0–9, full
mismatch maps, completion-incarnation counters, FBD/RT/BO/VA and
native submit/fence joins. For Passive compare actual six phase writer
generation/brightness/frame witnesses; for Active correlate complete
small, Ccl and mip outputs, matched footprint probes, glass views
and XR swaps, distinguish active synchronization perturbation.
Do not invent missing data after ring wrap. If COLD failed, preserve
recoverable archive and inspect exact failure before reattempt;
if material visual change, consider matched WARM or RESTORE control
using repack-cache-mode.sh, same signed native components. Conditional
C/D and separately calibrated GPU observer only after repeatability
evidence. No new hardware artifact or stock restore until user returns
results. Final commit verification is recorded in the private
LATEST-CHECKPOINT after push and obtain Git revision via git log -1.

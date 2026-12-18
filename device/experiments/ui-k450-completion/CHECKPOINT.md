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

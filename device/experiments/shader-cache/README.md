# Experimental shader-cache initialization

## Actual storage and startup

K449's iOS system root is read-only APFS on /dev/ufs_iosroot.
PID1 `reference/hakios-xnu-kernel/init/init.c` mounts a writable
ramfs on /private/var, synchronously calls `restore_var()` (fork/exec
`/hakios/bin/var_store load`, wait4), then later runs /hakios/etc/rc.
The exact K449 init binary is
`35a75837a53c42213d43f442e7e3e4fa2ca4fc47a8307e904a7fba13e58b8ef0`.
The observed K449 log confirms mount, load, and subsequent launchd
startup. The existing rc has one exec of Darwin launchd; stage.py
inserts a synchronous helper command before it. rc.jobs executes
after launchd and is unsuitable. Pre-rc init probes launch a simple
child and optional hello_dyn; no graphics consumers in this source path.
The helper itself checks PID1 is still init, its parent is PID1, UID0,
actual ramfs mountpoint/type/source, and the system APFS mount source.
The exact mount source string and PID1 name must match at runtime;
an unexpected value prevents certification and leaves caches preserved.

The actual persistent Lapis cache is
/private/var/mobile/Library/LapisShaders: archived K448 lapis_target.c
(SHA b813ca9d798633ed534f665261868c3314e7f37819662132b40185a7d9ef2f7f)
defines LAPIS_SPEC_DIR for specialization .nir files; Mesa's native
Panfrost disk cache uses its mesa/ subtree via MESA_SHADER_CACHE_DIR.
The code's fs_cache_get is process memory, not a persistent file.
The native pan_shader.c retrieves compiled variants with
panfrost_disk_cache_retrieve; misses compile/store. K450 fixes the
path to the same explicit directory before *all* screen entry points
and logs/declines unexpected external read-only Mesa seeds.

Archived HakiosMetalCA.m initializes legacy HAKIOS_METAL_CACHE
/private/var/db/hakios-metal-cache, then /var/tmp/hakios-metal-cache
or /var/tmp/hakios-metal-cache-UID if the owning user cannot use it;
these paths are archived or checked empty respectively. Root tmp/run
are excluded from var_store. The legacy compiler uses a read-only seed
/hakios/share/hakios-metal-cache if present; absent in the exact K449
image, and stage.py rejects a seeded root. The Mali core does not use
the alternate metal2vulkan backend (metal_m2v=1 is absent). CA's
emergency pipeline-library mirror in NSTemporaryDirectory may be used
if native pipeline-library open fails; no such fallback in the three
K449 captures. Do not clear app containers or framework pipeline
libraries; if fallback occurs, identify it separately before asserting
whole-boot cold status. Ordinary iOS built-in libraries are untouched.

## Modes and transaction

The read-only ramdisk rc selects COLD by default, WARM, or
RESTORE snap-<32 lowercase hex>. COLD may carry one explicit reference
snapshot ID; RESTORE pins the selected snapshot if no reference exists.
WARM leaves actual cache bytes and paths alone, updating only the ABI
provenance metadata to unknown if mixing incompatible builds. Mode
selection requires repackaging the small ramdisk and boot image with
unchanged kernel and renderer; Termux cannot modify the native APFS
volume. No automatic phone operation.

At boot:
- Validate exact path components by nofollow fd-relative opens and
  same-volume st_dev. Reject symlinks, file/device surprises, hard links,
  unexpected archive entries or unauthenticated snapshots. Only two
  explicit active cache roots are renamed.
- Snapshot ID is random 128-bit; original directories and their
  metadata are preserved by rename into a root-owned 0700 archive
  /private/var/db/lapis-shader-snapshots. A manifest authenticates sorted
  hierarchy/content SHA-256 plus owners/modes and file counts/bytes.
  New empty dirs get original uid/gid/mode. Missing cache leaves remain
  missing, so the original runtime creates them.
- ABI is the exact signed shared Gallium SHA-256 compiled into helper.
  Pre-existing unlabelled caches remain recoverable but are refused for
  automatic RESTORE. Restore validates manifest, exact ID and ABI,
  stages a metadata-preserving copy (Darwin fcopyfile), verifies copied
  contents, then archives current active trees and installs the copy.
- Two completed snapshots maximum; keep explicit reference and never
  prune the last populated snapshot. Prefer pruning empty snapshots,
  then oldest unpinned, only after new completed snapshot is installed
  and old manifest revalidated. Any incomplete transaction is preserved
  and rejected on later boots, requiring manual review; no broad rm.
- The deployed var_store has two 2 GiB slots, not an independently
  mounted APFS data volume. A captured run restored 1.55 GB of data,
  with 138 MiB of LapisShaders in ramfs later. Preflight limits cache
  bytes to 384 MiB and requires conservative 256 MiB working/store
  headroom; low space explicitly fails instead of sacrificing user data
  or reference cache. A later normal successful var_store save persists
  snapshots and caches. The transaction itself does not write a block
  device, trigger a full save or modify var_store. Until normal save
  finishes, the previous persistent store remains recoverable.
- Only once per boot via O_EXCL marker in /private/var/run (not restored
  between boots), with synchronous completion before launchd. On any
  failure emit NOT_VERIFIED_COLD; boot may continue with an unverified
  cache. Interrupted rename leaves private pending data rather than
  overwriting new active content.

## Verification and limitations

Slots 18–21 retain start, file counts, snapshot ID, completion and active
file counts. Native witness slots 22–24 retain BackBoard graphics and
first persistent lookup times, sampled hit/miss and AIR compile/in-memory
reuse counters. Per-process first events are emitted to the normal ring.
Counts sampled every 32 events; not a global sum, and hits later in a
cold boot can be new in-boot persisted cache entries. No cold claim from
compile latency alone. Require COLD_READY, zero active files, valid
timestamp before graphics/lookup, no invalidation/fallback, first native
and NIR evidence. Track normal var_store save success separately to
establish cross-boot snapshot persistence. Actual hardware access,
ramfs rename/copyfile, and sandbox ability to read the boot marker
remain unverified. Missing evidence means NOT_VERIFIED_COLD.

Host tests run with
`python3 device/experiments/shader-cache/test-cache.py` and
`python3 device/experiments/shader-cache/test-order.py`.
The host test uses real helper transactions on temporary trees and
Linux metadata copy; Darwin fcopyfile was cross-compiled, not executed.
The helper and native cache witnesses cross-build successfully. Build
with `bash device/experiments/shader-cache/build-helper.sh NEW_HELPER SIGNED_GALLIUM`.
Source policy for all future experimental images: use this stage and
report actual cache state, explicitly choose WARM or RESTORE for
comparisons. Never assume a cache initialization path fixes graphics.

## K450 image-mode controls

All three delivered K450 images request COLD. Same exact signed common
Gallium, helper bound to its SHA, helper staged in each before launchd.
A WARM or RESTORE experiment can use the same signed renderer/kernel and
helper, changing only the requested mode in the small ramdisk and
repackaging. No full recompilation. For example, while at the development
workspace:

```bash
mkdir -p artifacts/.gpu-k450-isolated-warm-control
bash device/experiments/ui-k450-completion/repack-cache-mode.sh \
  artifacts/.gpu-k450-isolated.XIK2LJ \
  artifacts/.gpu-k450-isolated-warm-control isolated WARM
```

For explicit RESTORE, select a validated snapshot ID returned by a
prior saved hardware run, then provide it in a separate new directory:

```bash
mkdir -p artifacts/.gpu-k450-isolated-restore-control
bash device/experiments/ui-k450-completion/repack-cache-mode.sh \
  artifacts/.gpu-k450-isolated.XIK2LJ \
  artifacts/.gpu-k450-isolated-restore-control isolated RESTORE \
  --snapshot snap-<actual-32-hex-id>
```

Replace the placeholder with the actual snapshot ID (without angle
brackets). The helper enforces same ABI and content manifest; both
selected and current caches preserved. An initial K449 unknown-ABI
snapshot is deliberately refused for automatic restore. A K449-compatible
cold comparison would require a separately packaged K449-derived image
with this same pre-launchd helper and matching ABI witness; do not
modify archived or currently installed K449 images. No additional mode
control image has been generated or scheduled. Future build templates
must invoke the cache stage before mkapfs and validate the actual
boot marker and first native persistent lookup before calling a run cold.

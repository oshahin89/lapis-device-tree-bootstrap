# K452 • first submission and visibility

Base 7cf1a1ce56d98c05e9fbe805eb6ce167e2fea55c. The four [private package manifests and Termux guides](ARTIFACTS.md) are offline results. No K452 hardware run yet. The phone is expected to hold K451-I. Verify that independently before using I. Never use an unknown hash as the predecessor.

## What changed

The deployed Darwin shim in the K442 private stage (SHA-256 9d9a7c32819b11ec3fa80d48aa642e5d14a9ad1356e6fd8d37e1489f6eaf1053) differs from the working copy. point.py reproduces its object, the original panthor_kmod object and the archived K451 raw library byte for byte before changing one initialization in a private source copy. The Mesa 26.3.1 input src/panfrost/lib/kmod/panthor_kmod.c is af45af5bc1ad45ddcf06e1b1b3c9e7ee42975af18bfc5590fd407046e21aed7c.

* In lapis_drm.c line 359 CREATE_SIGNALED starts reached at one. At 648–674 an asynchronous timeline signal adds pending work without lowering the previously reached value. Transfer at 588–625 and timeline_wait at 486–577 accept reached >= requested even with the new work outstanding.
* panthor_kmod.c around 971 initializes the tracked VM counter to zero. K451 pan_csf.c around 929 advances to **one** for the first fixture batch. The transfer around 752 and BO wait in panthor_kmod.c around 751–762 can both succeed early. A later correct native IRQ cannot retroactively protect an earlier CPU read.
* test-point.py executes the deployed shim functions with unfinished hardware fences. Both returns were 0 on draw one, then -ETIME on draws two and three. Starting the VM counter at one reserves the initially reached value. All three pending draws then return -ETIME and all three completed draws succeed. The test also covers reset, invalid handle, missing submission with/without WAIT_FOR_SUBMIT and independently progressing mock groups. This proves an early-success path. It does not establish whether a particular hardware job was still running at readback.
* I changes only this VM point and cache helper identity versus K451-I. G does the same versus K451-C, using its original kernel and passive live workload. No change to the kernel clean policy or production tree. A VM bind could already have advanced the counter on other workloads. Require actual sync points, multiple boots and matching cache conditions before generalizing.

## Independent observer O

Original timeline, K451-I kernel, original ten draws and first getBytes. The diagnostic uses K451-L Gallium for its direct BO accessor. The plugin compares the returned bytes with 1,536 aligned probes through the resource BO mapping immediately after a 192×192 read. It rejects unsupported mappings. This bypasses the transfer calculation but shares CPU cache visibility. It cannot exclude stale CPU lines. A fresh GPU destination seeded 0x3900 samples the source via the raw nearest shader at pixel centers, followed by a separate known pattern through the same path. Reject the copy evidence if calibration has any error. The sampler uses another fragment draw and cannot independently exclude a shared writeback defect. Read the original again after the extra submissions. Compare raw sample and reread maps to the first result. Additional no-draw Load and Clear passes and a constant-output draw use fresh attachments. RT1 is masked and undefined. No depth/stencil attachment is bound. Record the extra wait and timing perturbation. The original observer-free K451-I remains the comparison.

Each OBS summary bit in ascending order means sample, calibration, reread, Load, Clear or constant mismatched. Child exit retains the first oracle outcome unless setup failed. Require all six records and successful command status. Correct copy plus wrong first read can also mean late completion. Both wrong after confirmed completion favors producer, storage or shared ordering. Disagreement between transfer and direct access points to mapping or intervening writes. Require repeated evidence. Compare independent children 0–5, fresh pair 6/7 and resource reuse 8/9.

## Active L

K451-L selected only three command buffers. All 248 planned operations executed in the log, but none was the required IsrcCcl consumer. The selector also excluded phase zero. There is no evidence the missing query was attempted. K451-C had six such Ccl plans in 691 operations. In L command 82765161 the clamp downsample at 75 and mips 76–78 lead to a glass read at 80 via BO81 generation 1, with XR SID1 as destination. This is a candidate comparison edge.

L keeps K451-L Gallium and kernel. The plugin scans up to 4,096 commands and 256 operations per command including phase zero. It retains one exact pair and one alternative clamp → same backing mip → glass chain where available. K452 activation, scan and selection counters distinguish a missing chain from observation failure. Read K451 SAMPLES begin/end/wait/ok, Z, source taps where geometrically supported, bounded fallback alpha windows, direct-access return codes and K452 END. Follow subsequent consumers in the same command only. Reject any FBD without a matching resource, generation, level, layer, dimensions and batch. No attribution from the flush trigger alone. No guarantee of a cross-command swap join or actual sampled LOD. Treat missing observations as unknown. The extra transfers and queries affect timing. L is not a point correction test.

## Private reproducer

Use a fresh private root with a meter/count copy from the original K451 stage. Run point.py with its new common directory, then stage.py stage NAME ROOT. For o and l run bash device/experiments/ui-k451-investigation/run-451.sh ROOT NAME user. Run stage.py validate NAME ROOT then stage.py pack NAME ROOT and finally mobile.py ROOT. Keep common/build.log from the link. All Python scripts require assertions enabled. Do not rerun in populated stages. The public repository excludes private inputs.

## Results, priorities and limits

See [K451 evidence and exact pixel map](K451-results.md) and [upstream pins, transfer tests and PanVK matrix](UPSTREAM.md). The implementation and image manifest are in 941d28df8331cbe78caa7584d38092d8d2573a07. No physical K452 result exists.

1. First-use completion has a concrete host counterexample and fits the run 2 observation order. Test I versus archived K451-I first. A clean run alone is weak evidence because four equivalent draws passed before. Test G against K451-C for actual visible progression. The independently signaled BO case remains a separate test candidate.
2. Attachment writes, preload and ordering remain plausible if O reproduces errors across both reads and a calibrated GPU copy. Compare clear-only, load-only, constant and original results. Require calibration tag 188b20fb, bad=0 and full maps before classifying. Backing disagreement requires a second investigation of both the mapping and elapsed time. CPU direct probes are sparse. The GPU sample is a separate pass, not an independent compute engine.
3. The live surface-lock versus producer-fence gap merits a surface-specific lock test if the targeted VM shift changes only isolated results. Check L's selected source footprint and query before blaming blur. No GPU-visible uniform dump is guaranteed by a CPU buffer trace. Unmatched descriptors, missing coverage, truncated windows and unjoined swaps stay unknown.
4. An arithmetic-only error is less consistent with identical shader and descriptor bytes giving differing outcomes. No stale incarnation was recorded in I. Neither result rules out workload-dependent defects. Cache state, automatic brightness and final scanout remain independent variables.

## Validation and resume

All four gates passed independently, including the preserved native regression evidence digest 19d4da60c0a074dc7091fd7a88209626531704c6c24fa5f4c386ba50cf579809. This is archived evidence, not fresh device execution. Host tests covered filesystem failures and ordering, retention, v11 packing, phase accounting, texture views, half oracles, mobile dry run, mismatch rejection and rollback. Native wait tests with mocked hardware cover equal sequence reincarnation, 200 concurrent lifetimes, timeout/fatal handling, wrap and unconfirmed cleans. Historical K426 pass-load, K427 late upload and K429 old/fixed blend controls passed. The observer calibration's independent row coefficient is (37 × 768 + 17) mod 1024 = 785. An initial host formula omitted the row stride and was corrected before accepting calibration.

verify.py checks every embedded CodeDirectory page for cache-init, Gallium, test and plugin and rejects a mutated page. The inherited static freestanding lapis_count has no embedded signature and is pinned by exact hash, like the baseline kernel. This is no assertion of platform trust. O packaging initially rejected the extra plugin. The exact four-file allowlist now permits it only in O and is checked against K451-I. No other APFS file changes. All transfer blocks executed in temporary directories with no root actions. Device blocks passed shell syntax checks only.

From the repository root, these read-only checks use the original private files. The host tests create temporary compiler outputs. No image rebuild is needed.

```bash
D=device/experiments/ui-k452
W=artifacts/.gpu-k452.c6QIYO
F=.codex-attachments/d1235673-f4fc-445f-895e-04f38e8f91f5
python3 "$D/audit.py" "$F"/*/K451-*.bin
python3 "$D/verify.py" "$W"
python3 "$D/test-point.py"
python3 "$D/check-observer.py" "$W/o"
python3 "$D/test-live.py" "$W/l/lapis_hakios_metal.c"
python3 "$D/test-joins.py" .codex-attachments/bf6b*/9*/K450-ACTIVE* "$F"/*/K451-I*
python3 "$D/test-attachments.py"
for name in i o g l; do (cd "$W/$name" && sha256sum -c SHA256SUMS) || exit 1; done
```

For incoming private logs run ui-k450-completion/audit-k450.py first. Require matching retained build IDs. For O pass the log as a second argument to check-observer.py. For L run check-live.py and ui-k451-investigation/audit-live.py for the exact pair only. A missing query is unknown. If the live program never activated or the ring wrapped, do not infer absence of the workload. Keep COLD unverified on any marker, snapshot, order, miss or compile ambiguity. The owner should supply physical observations and SWEETLOG before further changes.

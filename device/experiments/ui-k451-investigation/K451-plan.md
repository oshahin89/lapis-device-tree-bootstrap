# K451 decision and validation plan
Implementation update — see [K451 hardware builds](K451-build.md) for the completed offline stages and remaining blockers.

[Measured baseline](K450-results.md) • [private artifact manifest](../ui-k450-completion/ARTIFACTS.md)

The deliverable here is an offline investigation and controlled test design. No K451 image is cleared for installation. Do not redeploy K450 to collect missing fields. The most useful visual test is matched source alpha and destination writeback on the actual small Isrc target. First establish a repeatable cache state. Keep the kernel change out of the live comparison.

## C — cache accounting and matched control

Hypothesis: the RAMFS proxy rejects a serializable store, or quota headroom is genuinely insufficient. The graphics marker may fail independently. Use K450 Passive's kernel, allocator, root layout, display and compositor. Stage the helper and cache witnesses only. Preserve the K450 binaries separately. Stage-cache adds one event per successful translation and per nonempty fresh native result per process (first only). The new signed Gallium identity must be used to build its matching helper. Do not restore an older ABI under this one.

1. Run the original fail-closed thresholds with new operands. Capture blocks, bfree, bavail, bsize, used, available, active, extra, byte limits and guard flags. Bits 1 invalid arithmetic or filesystem, 2 active cap, 4 restore cap, 8 store proxy, 16 RAM reserve. The retained failure includes end time, flags, used and available. Distinguish marker open, read or EOF and errno. File mode is explicitly set on the newly created no-follow descriptor. This does not bypass sandbox restrictions. No cache rename after a budget failure.
2. If bit 8 alone fires, verify deployed var_store and its format against source before replacing that proxy. Prepare a count-only path through its exact serializer, same skip list, hardlinks, ACL/xattr lengths, directory-time records, alignment, header and final block. Count after restore and before launchd, no device writes, no content logging. Cross-check against a private fixture's measured serialization. Charge longer archive paths, staged copies, manifests, fresh active directories and growth. Check projected packed bytes ≤ 1792 MiB including overhead. Keep an independent RAMFS allocation guard for available bytes ≥ 256 MiB plus rounded new page allocations and metadata. Check VM pressure separately. Reject missing, ambiguous, changed or unsupported measurements. Never accept a number supplied via boot args, historical log or an untrusted file. This decision remains gated because K450 recorded neither the operands nor an authoritative preflight serialization. If bit 16 fires, stop before mutation. Do not reduce reserves or prune snapshots to make the test pass.
3. On admission reuse the synchronous anchored transaction, preserve the previous trees by rename, verify zero active files, snapshot manifest, identity and metadata. Preserve last populated and pinned copies. Fail closed on incomplete pending trees. Explicit RESTORE only with an exact ABI-compatible verified snapshot and preservation of the current trees. Pre-K450 unlabelled data stays archived, ineligible for automatic restore. Verify a subsequent normal var_store save before claiming durability.
4. Require full boot evidence from check-cold.py. Reject wrap or missing witnesses conservatively. Both lookup kinds must first miss and yield actual successful compilation in the observed BackBoard process. A legitimate earlier other-process warm-up can cause a conservative rejection. Missing success is inconclusive. If verified COLD differs, repeat identical components WARM, then COLD under the same schedule before claiming a cache effect.

## L — first wrong live pixels

Use the same admitted cache mechanism and earlier live allocator. L0 is the passive comparison. L1 adds only bounded active reads on one structurally matched chain. Select by Isrc slot 3 XR, two indexed draws sharing the exact FP16 output subresource, Ccl read, mip writers and glass binding. Do not require six indices, rely on fixed command numbers or drop small surfaces.

* At the last upstream SID writer and both Isrc draws capture immutable encoded indices/vertex and constant slices plus actual bound GPU descriptors. Validate stride and bounds per index. Record viewport, sample count, depth/stencil attachments, compare/write masks, clip, scissor, color state and dynamic offsets. Attach the native FBD at batch emission by attachment VA, BO generation, level, layer, command and batch, independent of the triggering operation. Report unavailable depth or unmatched FBD explicitly.
* Derive masks from every indexed triangle. Sample interiors of first-only, second-only and overlap, plus controls outside each draw. For the K450 layout use (60,20), (0,0), (0,185) respectively, recomputing membership on each run. Capture all four real taps before each draw with alpha, input BO content generation, pre/post destination, unrelated layer guard, store/resolve and exact first CPU map. Compare to normalized FP16 bilinear output with measured precision bounds. Alpha near one and an eligible fragment with a transparent result is a strong discriminator. If source already transparent, work backward through the immediately preceding SID writer. Trace BO852-like output through all later writes and actual consumers, join swap and fence IDs. Keep ring budgets separate.
* Only if needed, L2 reads via calibrated native linear transfer or compute before CPU mapping. Require distinct sentinel destination and known-input control. Record added submissions, waits, flushes, pass breaks and second mapping. GPU-correct/CPU-wrong supports visibility. Both zero with positive coverage and nonzero source narrows to production or storage. Changing the result by observing it is a separate finding. If mapped output genuinely updates while hardware stays frozen, escalate to independent scanout evidence.

## I — independent group lifetime and fresh-pair crash

Keep K449 Allocator and original fixtures. I0 repeats K450 unchanged completion logic with identical crash breadcrumbs to I1. I1 changes only the two incarnation comparisons in test-completion.py. Require actual slot reuse with equal seq, clean requested and confirmed, then no duplicate clean on repeated same-incarnation wait. Do not bundle IRQ policy changes. Break wait counters into zero-budget polls, positive timeout, inactive, fatal and deliberate self-test. Record deadline, sync, group lifetime and userspace known_done key. Check handle reuse within the same process before changing that cache.

Instrument PID-relative PC, module slide, LR, SP, FAR and signal code using preallocated async-safe diagnostics. Mark pool drain, queue creation, sampler, upload, encoder creation, draw, commit, completion and destruction. Compare fresh 2→16 against retained 2→16 and independent 16. Only if the crash repeats, retain one object category at a time. Capture kernel group end and first missing submission. A clean skip on seq 1 in another child is not the crash.

## Manual schedule after a separate validated build

No physical operation now. Require a verified current full boot_a digest, exact target hash, existing stock backup, functioning external fastboot host/cable and recovery access. Keep the validated direct transition with --from-sha256 and full readback. Never infer the installed predecessor from capture order. No boot_b writes or routine stock reset.

* C/L, time from first Lock Screen. Record elapsed time from logo separately. 0–30 s idle, 30–60 unlock once, 60–90 Home swipe one page and back, 90–120 open Settings, 120–150 return Home, 150–180 open/close Control Center. Record actual timestamps, brightness, flicker and visible progression. Skip uncertain blind actions. A missing screen is a result. Instrumentation epoch is the first qualifying command, not the human stopwatch. Join actual gestures and phase markers. Keep lighting and boot conditions matched.
* I, no gestures for the first 180 seconds. Capture all eight child outcomes, ten run masks or signal context. For any cache-durability run allow the normal 300-second watcher after launchd and confirm the save in logs. Once back in Android collect promptly with the existing LapisLab collector and unique build label. Send original binary, SHA and timings privately. No extra experiment automatically follows.

## Offline reproducibility

From repository root, with private files supplied as three positional arguments to the audit

```sh
P=device/experiments/ui-k451-investigation
C=device/experiments/shader-cache
D=device/experiments/ui-k450-completion
T=$(mktemp -d)
python3 "$P/audit-results.py" "$1" "$2" "$3"
python3 "$P/test-completion.py"
python3 "$P/test-cold.py"
cc -Wall -Werror "$P/test-marker.c" -o "$T/marker" && "$T/marker"
cc -Wall -Wextra -Werror "$C/test-budget.c" -o "$T/budget" && "$T/budget"
python3 "$C/test-cache.py"
python3 "$C/test-order.py"
python3 "$D/test-audit.py"
python3 "$D/test-phase.py"
python3 "$D/test-active.py"
python3 "$P/stage-cache.py" "$T/gallium"
python3 device/experiments/ui-k443-native-views/test-view-contract.py "$T/gallium"
```

Passed with private archived inputs on the original host. The staged target and pan_shader compiled as arm64 Mach-O objects using the existing Mesa ninja commands. The diagnostic helper cross-built and signed against the old shared library for compilation validation only. No linked K451 renderer, flashable image, successful on-device cold proof or live correction is claimed. Next implementation gate is C preflight with exact component identity and an independent packed-size witness. Do not ship the host candidate as a general GPU fix.

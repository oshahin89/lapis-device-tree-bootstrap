# Lapis iOS 27 GPU bring-up: Codex handover after K428

## K452 checkpoint

[First VM point, observer and live comparison](experiments/ui-k452/README.md) and [verified inventory](experiments/ui-k452/ARTIFACTS.md). Base 7cf1a1ce56d98c05e9fbe805eb6ce167e2fea55c. Private stage artifacts/.gpu-k452.c6QIYO contains i, o, g, l, validation logs, original audit outputs, common and the Linux PanVK experiment. Preserve o-precheck and l-v1 as superseded partial stages. No phone operation. I and G shift the initial activity point, O and L retain the old timeline. Do not infer a compositor fix from the host reproducer. Cache remains unverified. First hardware step is the owner-run I guide after checking K451-I. Preserve the original three captures privately.

Implementation and manifests pushed and verified on main at 941d28df8331cbe78caa7584d38092d8d2573a07. [Independent K451 evidence](experiments/ui-k452/K451-results.md) and [reference comparison](experiments/ui-k452/UPSTREAM.md) record the current limits. The final report revision can be resolved with git log -1 --format=%H -- device/experiments/ui-k452/UPSTREAM.md. No build remains active. Reproduction and next log commands are in the K452 README. All 24 private files verified. The independent host Linux PanVK build stops at enumeration. The retained-pixel experiment awaits hardware and the serialized-capacity gate remains closed. Do not request new K451 runs.

## K451 historical checkpoint

K451-C, optional matched WARM, L and I completed host validation and private packaging. [Build and limitations](experiments/ui-k451-investigation/K451-build.md) and [hashes and mobile guides](experiments/ui-k451-investigation/ARTIFACTS.md) supersede earlier preparation notes. Main baseline be28aa920ecec449ee564d20543e0b8e83422452 plus this implementation. Resolve the release with git log -1 --format=%H -- device/experiments/ui-k451-investigation/ARTIFACTS.md.

Private root artifacts/.gpu-k451-hardware.AWeBpB contains final c, warm, l and i outputs, compiler logs and earlier failed stages. No build in progress. Next step is owner-run C after full K450 Active verification and external recovery preflight. No phone operation has been performed. Preserve the existing storage guard until deployed serializer parity is established. Check actual cache state on every boot. Compare C with L before interpreting active timing. I alone changes kernel completion. Retain the archived K450 images and all raw evidence privately.


## Resume here

Workspace: /home/oshahin/lapis-device-tree-bootstrap. Branch main,
origin https://github.com/oshahin89/lapis-device-tree-bootstrap.
Last hardware build source commit:
c2752e7238490e65fce69f77a4872873d48f3d2b. The current documentation-only
handover commit's full SHA is obtained with
git log -1 --format=%H -- device/LAPIS_GPU_CODEX_HANDOVER.md.
Its remote tip is independently verified at transfer.

**Historical K428 device state (superseded by the latest entry below).** ADB verified boot completed,
product lapis, slot _a, OS4.0.11.0.XPPMIXM. Full 64 MiB boot_a readback:
93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90,
matching the local original. SIM LOADED,ABSENT and airplane mode off;
no call/data test was performed. Modem partitions/config, CPU fallback,
stock backups and unrelated state were not changed by the handover.
No experimental flash after K428. Do not start by reflashing or resetting.

**Most useful next fact:** the K428 native nonzero BGRA8/XR10 GPU
copies, 16 Store reads, and isolated live draw and blit tests all
passed. The R32Float RT2 fixture fails for both color-0 formats, through
both independent mask sampling and the same-pass fetch route. This
does not yet isolate writer/store/sampling/fetch or prove causality for
the actual compositor. The earliest **live** incorrect content is
already in XR before conversion and physical scanout. Read the exact
six-process [K428 result](experiments/ui-k428-rt2-controls/hardware-result.md).

## Architecture and source map

1. Android boot_a carries the ordinary Android tail plus Lapis shim and
   SWEETXNU experimental payload. XNU, ADT and two APFS ramdisks are
   embedded; the small second APFS supplies /hakios userspace. Keep
   CPU fallback, modem and boot settings separate from a GPU test.
2. SpringBoard/UIKit changes scene state; BackBoard/CoreAnimation
   produces Metal command buffers. Adapter source:
   reference/hakios-xnu-kernel/components/metal/plugin/plugin/HakiosMetalCA.m.
   Inspect hakiosPathDraw:, hakiosDrawOnce:, hm_path_judge, hm_mask_begin,
   hm_read_render_pass, hm_spend_clears, and ca_paths.c.
3. tools/lapis_metal/lapis_hakios_metal.c records operations via
   record_draw/draw_pass and submits using pass_first_draw/run_draw.
   Follow texture_refresh and K427's texture_refresh_buffer_input for
   shadow inputs. content_begin/content_op/handoff_op mark producer
   resources; op triggering a submit can flush an earlier batch.
   Join resource identity, mip, group, sequence, and IOSurface, not
   merely adjacent log lines.
4. liblapis_gallium: target source in
   build/mesa26-linux/mesa-26.3.1/src/gallium/targets/lapis/lapis_target.c;
   exact deployed K422-based staged source in
   artifacts/.gpu-shader-cache-k422/lapis_target.c. Follow stage_new,
   lapis_gpu_pass_begin3, lapis_gpu_draw2, lapis_gpu_tex_copy/read.
   Format 55 = R32Float, 115 = RGBA16F, 552/553 live XR carried in
   16-bit UNORM words. Translator:
   build/mesa26-linux/mesa-26.3.1/src/compiler/air/air_to_nir.c.
   Inspect Panfrost pan_helpers.c batch masks, pan_job.c tile preload/
   resolve, pan_cmdstream.c blend/format selection, and
   src/panfrost/compiler/bifrost/bifrost_nir.c fetch lowering within
   Mesa. Actual QuartzCore AIR emits a coherent FRAG_RESULT_DATA2 fetch;
   native offline compilation of test AIR verified the same binding.
5. tools/mesa/lapis-drm/lapis_drm.c submits Panthor work and fences through
   device/xnu27-patches/lapis_touch/lapis_gpu.c. MiniIOSurface maps the
   pixel allocation; MiniIOMobileFramebuffer takes XR and converts to
   BGRA. Port patch orchestrator: device/xnu27-patches/apply.py. The
   K424 patch edits MiniIOSurface.cpp; see the exact generated build
   tree, not just dirty checkout state. A matching CPU fingerprint at
   producer and swap is not an independent GPU read of tile contents.

## Experiment ledger

| Build | Difference, evidence, and outcome |
|---|---|
| K205/207 | Archived graphics pair rendered Home and Settings responsively for minutes. A separate later camera/shared allocation issue occurred. K208 added persisted NIR with new Gallium; the same original Metal adapter appears in K208/K228, which did not guarantee lasting stability. |
| K401–414 historical bridge | Wallpaper/RunningBoard, DontCare aux handling, display-link timing, specialization waits, and handoff tracing. Readiness improvements in K406/410 did not fix freeze. K411's shadow-copy witness missed aligned direct XR; K412–414 moved upstream; K414's full XR hash stayed fixed despite UIKit input. See local archives and GPU plan; not every build number has a completed capture. |
| K416-reuse | One defined BGRA8 reuse first-read failed; scoped cache reread restored it and GPU copy matched. Defined XR cases passed. This was a separate CPU visibility failure, not live freeze proof. No need to repeat other K416/K417 candidate images without new evidence. |
| K418 / 8be7a04 | Scoped presenter sample had a gate incompatible with the actual plane geometry. Froze, no valid pair. |
| K419 / 4e12350 | Corrected sample gate; live before/after cache tags equal; producer/submission/presenter correlated, not independent GPU samples. |
| K420 / b2d3d4d | Live scratch-copy zeros without a known positive calibration. Invalid as a claim about GPU content. |
| K421 / ba3bf52 | Known nonzero scratch-copy calibration failed; old private zeros cannot be trusted. |
| K422 / d062998 | NIR build-ID namespace; 264 recompiles, freeze stayed. |
| K423 / f25694b | Reinserted only signed K205 Gallium on modern stack, symbol-compatible. Same freeze and four Store alias failures. Does not exclude the old adapter, kernel/DRM, or joint ABI problems. |
| K424 / 7e60095 | Demonstrated normal read-only CPU lock coherency fix for GPU-imported IOSurfaces; all 16 Store checks passed at first read. Froze visually. |
| K425 / 0a6a89d | Fixed invalid CPU path culling on mutable bindings. First run flicker-free but frozen/missing glyphs. Exact warm repeat black; exact cold test dim/flickering. Keep the binding correction, not the one-run visual claim. |
| K426 / 62f0463 | Broad DontCare encoder-boundary change. Flicker recurred; targeted same-target RT2 witness did not fire. 16 Store checks passed. Reverted in K427; don't reintroduce based on a predicate alone. |
| K427 / 291f76b | Buffer-backed input refresh at submission. Warm and equivalent cold runs still froze/flickered, 16 Store first reads identical; monolithic new test SIGSEGV after BGRA pipeline link before draw result, blit not reached. |
| Exact cache comparison / 306da0a–2743885 | Byte-identical sanitized cold input payload across exact K425 and K427, except archive generation envelope. K425 built 304 NIR stages; K427 built 281. New Mesa files validated. No useful visual recovery. Original cache records restored independently from newest unrelated state. |
| K428 / c2752e7 | Change only signed test program, retaining K427 production adapter. Completely black screen; native and Store and isolated live draw/blit pass; both RT2 format controls fail. |

See [GPU plan](lapis_ios27_gpu_plan.md), cellular plan and per-build
README/hardware-result files under device/experiments for additional
history. K205 archive SHA-256
8e39123470ad3506981da3e8ba67a5ba6708d22b03bac45ca16e3416e380e2d8;
Metal adapter SHA-256
b1ecc359e790105a81fc735bc75fada7ccb299992a243a0c9db352ca598413f8;
Gallium SHA-256 c2c6483d17469579d3238df06b77f9d3938bd5d474865c99906dada8cd4340b8.
K205 has 82 embedded APFS entries vs modern 96, different shim/kernel/
ADT/boot settings/modem setup, same early ramdisk and Android tail.
All 39 original adapter Gallium imports resolve on modern Gallium,
but this is not a structure/layout ABI or runtime proof.
Do not treat a wholesale K205 rollback as a one-variable experiment.

### K428: confirmed versus still unknown

- iOS and SpringBoard initialized, UIKit hit Home-window views;
  BackBoard and the GPU ran. More than 4,500 XR conversion frames.
  4,461 successful recorded completions, no recorded omissions or
  failures. Familiar initial AS2 and later nonfatal 0x858 faults,
  no observed compositor/SpringBoard signal or GPU shader timeout.
- Warm generation 375 loaded. Source XR was nearly black before
  scanout, and converted center black. Live commit 143646035,
  group 1 seq 349, surface 4 and swap 119 agree on f3221845.
  13 scoped CPU sample pairs matched before/after. Backlight command
  level 642–1346 is not measured luminance and cannot account for
  the near-zero source pixels. K425 cold also had nearly black
  source pixels with command level up to 3541.
- Six tests each normal exit; no signal or timeout. Native nonzero
  BGRA8/XR10 first reads and prior-destination preservation matched.
  All Store reads matched. Live draw/blit each passed both nonzero
  and late-update phases. Old K427 SIGSEGV not reproduced in isolated
  K428, not proven fixed in the original process; faulting PC unknown.
- RT2 BGRA8 and XR10 exit 1, phase 0 same-pass fetch fails and
  independent-mask sample fails. First color mismatch at (0,0)
  recorded zero vs expected 0x80 BGRA and 0x2020 XR channel 0.
  The test does not log the exact failing raw mask values. Requested
  coverage was 0.5, not confirmed. Both captured batches have RT2
  bound, clear and writeback bits 05, and consumer fetch bit 04.
  The fixture has an RT1 hole unlike the live MRT layout.
- Warm fbfetch 00 on some live trace records is not proof of no fetch:
  cached NIR load drops a trace-only AIR metadata field. Cold captures
  had actual compositor RT2 fetch. Do not interpret K420/K421
  uncalibrated private zero-copy measurements.

### Preserve / prioritize

1. Preserve K424's GPU-imported read-only IOSurface lock visibility
   patch (ui-k424-iosurface-cpu/iosurface-cpu-read.patch). No global
   flush, no new GPU wait, no ordinary CPU path change.
2. Preserve K425's immutable snapshot coverage culling guard
   (ui-k425-path-inputs/coverage-binding.patch) and K427's demonstrated
   late CPU texture update behavior (ui-k427-live-texture/live-texture.patch).
   Neither has been shown to fix real CoreAnimation.
3. Keep shader-cache investigation closed. Build ID v2 compatibility
   stays. Original warm caches from 370 were restored into the
   unrelated state of 374, verified generation 375. K428 then saved
   376 and 377 normally; current valid header generations are 377
   and 376. Do not reset current state just to get old caches.
4. Strongest next lead: R32 attachment writer/store/binding. Use
   writer-only pass and a known nonzero RT2 clear/upload control.
   Compare lone RT0 vs lone RT2 vs densely bound RT0/1/2 (K428 has
   an RT1 hole). Check raw mask words and first failing coordinates
   through a separately calibrated read path. Then compare same-pass
   fetch and split-pass sample preserving the attachment. Inspect
   per-target format packing, plane locations, preload/resolve and
   batch barriers with that discriminator before changing rendering.
5. Only then probe actual CoreAnimation's coverage and corresponding
   XR color with a valid independent known-nonzero measurement.
   If the fixture passes after isolation, investigate resource reuse,
   pass boundaries and read/write aliases in the live chain, including
   the K205 modern-ABI adapter comparison. No broad clear/cache policy
   or speculative synchronization. Keep panel/brightness and missing
   glyph causes separate until a path links them.
6. Separate outstanding defect: reproduce K427 Store-then-live in
   one process with per-stage checkpoints or a usable fault PC and
   bisect resource lifetime/previous state. Do not infer a production
   crash from standalone failure. No GPU suite-wide success until
   all cases and responsive visuals pass on repeated boots.
7. This handover authorizes no new flash. Obtain new direction before
   another physical test. Keep handset on stock Android until then.

## Local artifacts and offline reproduction

All paths relative to the checkout unless absolute. Paths describe
local material; raw data/binaries have not been pushed.

| Item | Local path |
|---|---|
| K428 full raw SWEETLOG | artifacts/.gpu-k428-rt2-controls/run.ZWPWQ5/sweetlog-20261217T120555Z.bin |
| Verified K428 image and tools | artifacts/.gpu-k428-rt2-controls/{k428-rt2-controlsa.img,SHA256SUMS,build.sh,full.log,lapis_content_test.m,root.apfs} |
| Prior captures | artifacts/.gpu-present-cache*, .gpu-live-graph-k420, .gpu-live-graph-k421, .gpu-shader-cache-k422, .gpu-k423-k205-gallium, .gpu-k424-iosurface-cpu, .gpu-k425-path-inputs, .gpu-k426-pass-load, .gpu-k427-live-texture under artifacts, with run.* and replay-* folders |
| K425 original/warm/cold | artifacts/.gpu-k425-path-inputs/{run.XnC9Vv,replay-warm.VXW72J,replay-cold.VrKwCR} |
| K427 warm/cold | artifacts/.gpu-k427-live-texture/{run.QMLAhD,replay-cold.ONJVhX} |
| K416 reuse | artifacts/.gpu-content-audit/reuse-probe-package plus device-runs |
| Stock rollback and K205 image | device/os4011_readback/boot.img; artifacts/.xnu27-k205/k205a.img |
| Modern XNU and early payload bits | artifacts/.gpu-k424-iosurface-cpu/kernel.macho; artifacts/.gpu-content-audit/{k414-adt-repack.bin,k414-ramdisk0.apfs,package/k416.cmdline.txt} |
| Private verified rollback / cache archives | artifacts/.gpu-cache-controls.{lMNJ2p,Zc7M42,C942lw,7C9Z30}; contains unrelated private data, never upload |
| Reference/tools | reference/hakios-xnu-kernel, reference/sdks/iPhoneOS16.5.sdk, reference/ldid/ldid, /usr/lib/llvm-21/bin, $HOME/theos, $HOME/.local/opt/mesa-host (LLVM 20 llvm-as), $HOME/ios27 |

Use these offline commands from the checkout:

    export PYTHONDONTWRITEBYTECODE=1
    D=device/experiments/ui-k428-rt2-controls
    LOG=artifacts/.gpu-k428-rt2-controls/run.ZWPWQ5/sweetlog-20261217T120555Z.bin
    python3 "$D/summarize-k428.py" --self-test "$LOG"
    python3 "$D/test-supervisor.py" artifacts/.gpu-k428-rt2-controls/lapis_content_test.m
    python3 device/experiments/ui-k425-k427-isolation/trace-join.py --self-test "$LOG"
    for t in device/experiments/ui-k{422-shader-cache,424-iosurface-cpu,425-path-inputs,426-pass-load,427-live-texture}/test-*.py; do python3 "$t"; done
    python3 device/experiments/ui-k226-2026-12-10/test_spec_wait.py artifacts/.gpu-k427-live-texture/lapis_hakios_metal.c

Exact staged K428 build inputs (xnu-clang arm64e, theos SDK/linker,
LLVM 20 AIR assembly, pacstrip and ldid), with a *new* output folder:

    export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
    export HAKIOS_CA_SOURCE="$PWD/artifacts/.gpu-k425-path-inputs/HakiosMetalCA.m"
    export LAPIS_CORE_SOURCE="$PWD/artifacts/.gpu-k427-live-texture/lapis_hakios_metal.c"
    export LAPIS_CONTENT_TEST_SOURCE="$PWD/artifacts/.gpu-k428-rt2-controls/lapis_content_test.m"
    export LAPIS_RT2_SOURCE="$PWD/device/experiments/ui-k428-rt2-controls"
    bash artifacts/.gpu-k428-rt2-controls/build.sh "$PWD/artifacts/.gpu-shader-cache-k422/root/lib/liblapis_gallium.dylib" "$PWD/artifacts/.gpu-k428-review-output"

Reconstruct test source by applying K427 hardware-regression.patch,
then isolation/k427-test-controls.patch, then K428
separate-test-processes.patch and rt2-control.patch to an isolated
copy in that order. Reference checkout has its own dirty files. Use
mkapfs.py, tools/ios-sweet/mkpayload.py, and tools/lapis_boot_pack.py/
lapis_lz4.py for header/layout checks; K428 APFS showed a single
changed entry (/bin/lapis_content_test), exact same Metal and kernel/
Android tail/ADT/boot settings. Verified K428 image SHA-256
ed37ca410cc9ce772c28ddc957b43f1a08f1f404b31207eb4ec8263446cbf0c4.

## Preserved Codex workspace

Tracked diff SHA-256 before handover
b5ff0517d6b5c203a5e907d9b87c5f5dfc330854853308b89179570080f61570
from git diff --binary -- .; those local edits are not part of the
handover commit. There were 70 ordinary untracked status entries before
handover text, excluding ignored files and untracked directory contents.
The following existing modified files are deliberately left alone:

- device/experiments/ui-k243-cpu/README.md
- device/lapis_ios27_cellular_plan.md, device/lapis_ios27_gpu_plan.md,
  device/lapis_ios27_plan.md
- device/xnu27-patches/apply.py, device/xnu27-patches/lapis_touch/lapis_gpu.c
- device/xnu27-userland/hangdump.c
- tools/lapis_metal/build-hakiosmetal.sh,
  tools/lapis_metal/lapis_hakios_metal.c, tools/lapis_metal/lapis_mtltest.m
- tools/lapis_shim/loader.c, tools/lapis_shim/twifi.c
- tools/mesa/lapis-drm/lapis_drm.c

No stash, reset, clean, or overwrite of these paths or the ignored
reference source. Built candidates used staged sources. Continue with
explicit path staging and normal fast-forward pushes only; never
upload raw logs, binaries, private cache/state, credentials or backups.

## K434 capture and K435 diagnostic checkpoint

K434 integer mip fetch remains broken with the experimental Valhall staging
change. Stock boot was restored with a full readback match. See the
[sanitized capture and full process matrix](experiments/ui-k435-lod-controls/K434-result.md).
The complete K434 SWEETLOG remains in the local K434 Valhall capture artifact
directory, under timestamp 20261217T135526Z. K435 stages a test-only update
on the validated K433 baseline; see [build, validation, and decision
criteria](experiments/ui-k435-lod-controls/README.md). Hardware K435 results
are pending. Keep the integer fetch defect, intermittent BGRA8 Store
failure, and stale CoreAnimation surfaces separate until a live trace ties
them together.

## K435 capture and K436 controlled experiment

See the [complete K435 process and pixel matrix](experiments/ui-k435-lod-controls/K435-result.md).
The complete local SWEETLOG is the 20261217T141531Z capture in the
K435 installation run directory. Stock boot_a was restored and independently
verified over the full partition. The permissive sampler fixes integer mip
selection in the slot-0 control; the normalized filtered path does not
show the same mip-0 collapse. Its first pixel was at the clamp-to-zero
corner, where measured values are exactly one-quarter of the correctly
selected/blended texel. There is no compiler correction to carry forward.
K436 holds the renderer constant, keeps all controls, and adds a centered
comparison with three sample positions logged. It is verified locally,
not flashed. Separately, the capture shows Home hit-testing with continued
GPU completions and alternating near-black producer content, but no
evidence of a SpringBoard or BackBoard restart during unlock.

## Mobile-only hardware workflow

The [Termux kit](experiments/mobile-lab/README.md) documents exact K436/stock
hashes, phone and host recovery prerequisites, independent boot readback,
private artifact transfer, SWEETLOG commands and the hardware matrix.
Both 64 MiB images were copied to the phone and validated by on-device
hash and size. Termux root and private script checks passed; read-only
capture/report and bad-digest/noninteractive rejection were exercised.
Stock Android and boot_a were left verified; K436 was not flashed.
If Android does not start, the phone's own Termux is not a recovery
option. No independently tested off-site fastboot or OTG rescue is assumed.

### Termux preflight verified on the phone

Use environment cleanup on **every** Termux-to-Android Magisk invocation,
including the read-only checks, flash, full readback, SWEETLOG capture,
stock restoration, and report commands in the kit. Direct su may inherit
Termux's LD_PRELOAD and LD_LIBRARY_PATH, causing Android's linker to reject
libtermux-exec-ld-preload.so. Use the `S`, `I`, and `K` variables from the
[Termux kit](experiments/mobile-lab/README.md#termux-on-the-phone):

    env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c id
    env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c "/system/bin/sh '$S/check-device.sh'"
    env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c "/system/bin/sh '$S/flash-test.sh' --dry-run '$I' '$K'"

The owner ran these successfully on lapis, Android 17,
OS4.0.11.0.XPPMIXM, slot _a. Stock boot_a and K436 image SHA-256 both
matched, and the last line was `Preflight OK; NO WRITE`. K436 remains
unflashed; no reboot or device write was requested.

## K436 mobile result, K437 isolation and iDroid reference

[Verified K436 capture](experiments/ui-k435-lod-controls/K436-result.md):
mobile-only installation, collection and stock restoration were reported
successful, and the uploaded complete log matched its independently reported
hash. First integer control passed; second died after the pipeline link
message with no usable user PC and before verified second-case output. The
centered controls did not run. Preserve K436 and all production state.

[K437 offline candidate and full mobile commands](experiments/ui-k437-isolated-lods/README.md):
only /bin/lapis_content_test differs from K436; 17 isolated LOD children
with the five centered ones first, original eight regressions, scoped stage
markers and optional signal context. Supervisor stress tests and compilation
passed offline. No phone contact, reboot or flash during K437 prep. Exact
candidate SHA-256:
93935c70c5a5531a8990a01d273bbcd6b64cac1c00c9f51342780d87f65eb3fb.

[iDroid technical comparison](research/idroid/TECHNICAL_COMPARISON.md):
pinned public compatibility kernel, renderer and dependencies; adjacent
Android Vulkan failures distinguished from native Lapis behavior. Relevant
test patterns are plain level fetch vs sampler-conditioned sampling, exact
subresource identity, and CoreAnimation-shaped in-place/attachment load-store
checks. The added independent arithmetic oracle validates first/center/last
and every 16x16 filtered reference pixel. No direct fix established and no
production source imported or altered.

## K437 private delivery and offline blur follow-up

[Owner-only transfer instructions](experiments/mobile-lab/PRIVATE_TRANSFER.md)
record the unchanged K437 size and SHA-256, verified local availability,
the Drive sign-in/explicit one-file approval blockers, and read-only Android
verification. No artifact upload, network service change, phone write,
or reboot was initiated.

[Offline K436 blur witness](research/idroid/LIVE_BLUR_TRACE.md) identifies
one live command where same-wrapper output advances RT0 levels 0/1/2.
The code's identity check is wrapper equality only; there is no sampled
view/level confirmation or matched producer pixel. A batch labeled with
the current glass op can be a flush from the earlier blur writer.
`audit-blur-trace.py` publishes aggregate trace coverage only.

## Codex takeover after Dot

Codex resumed primary development from independently matching local
and remote `main` at `63a362cec49a9fac6f56760770b95806ec84a333`.
K436 remains the latest hardware result. K437 is the prepared experiment.
Existing tracked work in progress and local artifacts stayed in place.

Private compressed workspace-file downloads in the owner's Codex
conversation are the preferred artifact delivery workflow. K437 was
verified and packaged
locally with byte-for-byte decompression verification. The
[K437 mobile procedure](experiments/ui-k437-isolated-lods/README.md#mobile-workflow)
records the archive digest, full boot readback, SWEETLOG collection
and independent recovery prerequisites.

The [offline source follow-up](research/idroid/LIVE_BLUR_TRACE.md#codex-source-follow-up)
identifies concrete observation points for attachment slices, sampler
views, mip producers, load boundaries and discard. Use the K437
per-process SWEETLOG summary on the next capture. If centered controls
pass, prioritize exact subresource identity and calibrated pixels from
the first blur edge through glass to XR. Keep BGRA8 Store and cross-case
SIGSEGV reproduction independent.

## Workspace-file delivery follow-up

The earlier Codex Desktop conversations used Markdown links to absolute
workspace paths for the Wi-Fi experiment archives and K212 ZIPs. The
K212 conversation included four numbered ZIP parts. The historical
session metadata identifies the same desktop originator as the takeover
conversation, with older client versions. The current desktop client
has a workspace-file Download copy action that resolves the file on its
owning host. The PR/worktree attachment API is a separate feature.

K437 was linked using the historical workspace-file format. The
unchanged gzip and optional four ZIP-wrapped chunks were verified
locally. Extracting the chunks in order reproduces the gzip byte-for-byte.
Android download availability depends on the client and connected host.
It remains to be confirmed on the owner's Android client. Use the
host's Remote conversation for this path. Cloud and regular chat
sessions have separate file access, so switching the session type
does not establish access to the workstation archive.

## K437 hardware and K438 matrix

[K437 hardware result](experiments/ui-k437-isolated-lods/hardware-result.md)
records a wrapped but complete 25-process window. All five centered
cases passed. Default nonzero integer fetch returned mip 0. Slot-0
permissive fetch selected the intended levels. Five late corner cases
failed GPU initialization before validation. Native group error -4 is
a backing-page allocation failure. The allocator recycles only single
pages despite freeing multi-page groups page by page. Group-specific
pool counters are still needed to distinguish the observed allocation
failure's exact component and measure exit cleanup.

Touch reached Home and Dock, and the live compositor continued
submitting. Stable dark and black XR contents were present before
conversion and persisted through touch-related redraws. K437 still
has no calibrated live blur intermediates or actual sampled mip/layer.

[K438](experiments/ui-k438-gpu-controls/README.md) is a test-only
19-child schedule on exact K437. It varies the sampler clamp and mip
filter at each texture slot using the same sampler slot, prioritizes
the previously blocked cases, and explicitly reports skips after a
failed GPU initialization. Use the separate live trace and calibrated
pixel witness described there before pursuing a production rendering
change.

## K438 interaction evidence and K439 display diagnostics

The owner reached Home and answered a working call by touch while
the physical display showed the dim, flickering Lock Screen. The
[K438 result](experiments/ui-k438-gpu-controls/hardware-result.md)
joins 400 waits, swaps and framebuffer readbacks, all falling into
two repeating input/output tuples. No distinct correct call frame
was measured. The matrix results are missing from the wrapped ring.

[K439](experiments/ui-k439-display/README.md) stores bounded matrix,
process and allocator records in existing SWEETLOG header padding.
It adds address and swap identity to the existing display sampling.
The kernel changes are confined to three diagnostic objects and the
ramdisk change to the test executable. The verified K438 baseline
and native renderer are kept for comparison. Separate calibrated
CPU/GPU pattern and live-blur readbacks remain follow-ups. Use a
fresh K439 capture and the fixed-record reader before repeating
the sampler matrix again.

## K439 hardware evidence and K440 diagnostic images

Codex continues development on main. Deliver boot images privately
through Codex Remote workspace-file downloads. Full gzip and four
ZIP-wrapped parts remain local. Keep captures and boot artifacts out
of Git.

The [K439 hardware report](experiments/ui-k440-fetch/K439-result.md)
verifies eight matrix cases and 19 child exits from fixed retained
records after a ring wrap. NEAREST restores tested Metal integer
fetch at LOD 1 across both texture indices and both clamp ranges.
Home interaction and answered call remain functional with stale,
dim visible output. Two late XR and framebuffer tuples recur, without
a calibrated visual identity or known physical scanout address.
K439 recorded no group allocation failure or firmware retirement.
The allocator can reuse returned pages for single-page requests;
multi-page group requests still depend on the bump tail.

[K440](experiments/ui-k440-fetch/README.md) uses identical integer
fetch instruction streams and test-only NEAREST bindings to compare
the original failing fetch and chain controls. A separate presentation
image submits known CPU and GPU BGRA sources into the native queue.
Run the fetch image first and restore stock before running the
presentation variant. Bring the two SWEETLOG captures back privately.
[K440 mobile commands](experiments/ui-k440-fetch/mobile.md) include
read-only checks, flash dry-run, full boot partition verification and
recovery prerequisites. Reopening live QuartzCore analysis requires
the exact first incorrect view/subresource, with readbacks separated
from trace-only evidence.

## K440 results and K441 production fetch correction

Both unwrapped [K440 captures](experiments/ui-k441-txf/K440-result.md)
are independently verified. Original integer fetch mask 1 and mip
chain mask 0 improve to 7 and f with the isolated NEAREST test binding.
The four calibrated BGRA phases were physically visible, and ten
source/mapped fingerprint samples match. The normal UI still appeared
stale in both runs. The presentation run carries no Home Screen scroll
witness.

[K441](experiments/ui-k441-txf/README.md) gives Valhall 11 samplerless
mip-capable fetch a private descriptor in resource table 7. Texture
view state and table 3 remain intact. The relink changes the Mach-O
UUID used for machine-code cache separation. Keep the K440 binaries
as baselines and use the [mobile commands](experiments/ui-k441-txf/mobile.md)
for K441. No phone-side state was changed during development. After
hardware testing, check the unassisted masks and MRT/Store/native
regressions before interpreting the live appearance. The exact live
variable-blur / glass producer and sampled mip/layer remain open.

## K441 validated renderer baseline and K442 live subresource evidence

The [K441 capture verification](experiments/ui-k442-live-views/K441-result.md)
confirms all 19 isolated exits, eight corrected matrix cases,
unassisted fetch mask 7, unassisted chain mask f, all five centered
controls and native/Store/MRT regressions. Preserve the Valhall
table-7 samplerless fetch correction. Stale physical UI and
touch-driven Home Screen activity coexist in the raw capture.

[K442](experiments/ui-k442-live-views/README.md) adds bounded
BackBoard view/BO-generation and attachment metadata using the
existing command/op trace keys. It adds isolated 13-tap half-float
filtered rebasing and partial mip-chain controls. The live
trace performs no GPU readbacks or added waits. The eight matrix
cases remain callable; the new fixed slots prioritize live
witnesses and masks. Capture the owner-observed lock/unlock/swipe
timing and return the fresh SWEETLOG after using the
[mobile commands](experiments/ui-k442-live-views/mobile.md).
Do not infer actual sampled LOD from the view range. The first
incorrect live operation remains unresolved pending K442 hardware.

## K442 result and K443 native texture views

[K442 raw evidence](experiments/ui-k443-native-views/K442-result.md)
confirms the first isolated LOD0 draw yielded zero while the
other mip levels and original unassisted chain passed. The
filtered children were blocked by the native new-view stub,
before any filtered pixel oracle. BO 84 and BO 180 producer
mip batches have completed fence witnesses, but the traced
commits precede the first recorded UIKit touch at 124 seconds.

[K443](experiments/ui-k443-native-views/README.md) keeps K441's
Valhall table 7, implements scoped native same-format 2D mip
and single-array-layer views, adds repeated/reversed first-use
tests and a full-range 13-tap control. It records the known
blur shader's CPU source-level word with the existing trace
keys. The later window is 125–155 seconds to catch the owner
gestures. The actual GPU-selected mip and first incorrect
live pixel remain unknown. Apply the [Termux instructions](experiments/ui-k443-native-views/mobile.md)
and return the fresh SWEETLOG after physical testing.

## K443 result and K444 spatial reference

[K443 capture](experiments/ui-k444-spatial/K443-result.md)
verifies all integer controls and scoped native view contract.
The K443 13-tap near/linear sampler uses normalized zero-border
addressing with linear image filtering. Independent bilinear/
half arithmetic reproduces all recorded center/corner and old
mismatch counts, including the first GPU-filtered chain.
The old uniform oracle was incorrect at boundaries.
The second chain permutation crashed without captured PC/LR.
The later BO731 chain is bracketed by actual UIKit events and
shows distinct CPU-requested and destination mip levels, with
completed fence witnesses. Actual GPU-selected LOD and
first incorrect live pixels remain open.

[K444](experiments/ui-k444-spatial/README.md) preserves the K443
production renderer exactly in its primary image; spatial
oracle, edge/zero, boundary and interior controls and eight
isolated chain children replace the previous diagnostic suite.
A separately identified optional adapter adds bounded
intrusive readback for one later adjacent-mip chain. Test the
primary first, restore stock, then the readback variant with
comparable gestures. See [Termux commands](experiments/ui-k444-spatial/mobile.md).

## K444 hardware result and K445 producer focus

[K444 hardware audit](experiments/ui-k445-producer/K444-result.md) confirms both captures retain all 18 passing children, both full-range masks 3f, native view contract 1, and all eight filtered chain children passing. The readback capture wraps by 169538 bytes. All 17 validated regions contain zero words, with full mip4/5 coverage. In the selected live command 127030073, op15 is the last recorded mip0 writer of BO345 generation2 before op16; batch8 sequence783 completed. Expected mip0 content and the actual upstream inputs remain unknown. BO176 same-mip operations 5/6 are not proven dependencies. Operations 21–24 consume BO345 into XR output, but the previous shader-name predicate missed glass readback and there is no exact selected-command SID4 handoff record.

[K445](experiments/ui-k445-producer/README.md) is a pair of bounded diagnostic images. The primary records the exact upstream writer and resource-level candidate graph with native BO/view/transfer metadata; the active variant adds spatial coverage and producer/input/blur/XR readbacks, which can change synchronization. Primary first and active second after a verified stock restoration. Preserves K444 renderer decisions and skips the already validated synthetic boot sweep. The first incorrect pixel is unresolved; no speculative fix. Private compressed workspace delivery uses [verified checksums](experiments/ui-k445-producer/ARTIFACTS.md) and the [complete mobile commands](experiments/ui-k445-producer/mobile.md). Do not upload private boot images or raw SWEETLOG. Codex remains the primary development agent.

## K445 result and K446 XR producer isolation

[K445 audit](experiments/ui-k446-xr-producer/K445-result.md) confirms both complete captures, persistent UI activity and same XR→RGBA16Float→blur topology in different scenes. Active op4/5 use VfxU10Xh + TimgA2Xhfcu_Isrc; full BO331 g5 contents are zero after both while sampled SID1 BO63 g0 contains nonzero raw color and alpha. Op6 consumes the zero input. Both glass regions keep their sampled fingerprints. Active readback adds batch boundaries, so its black physical display cannot be attributed to a specific mechanism. Active SID1 handoff and the stable later presentation tuple are witnessed; physical scanout identity and expected shader output remain open.

[K446](experiments/ui-k446-xr-producer/README.md) targets the actual XR producer family and captures private runtime AIR, NIR, native binary/address joins, geometry/UBOs, blend and effective native sampler/view witnesses without live readbacks. Nine isolated, known-input offscreen XR/half, MRT, clear/load, Store, scheduling, backing, buffer-transform and constant-output cases separate coverage and sampling. They use a calibrated minimal shader; exact original AIR and the valid live fixture oracle await the new log. All validated renderer corrections retained. See [private delivery hashes](experiments/ui-k446-xr-producer/ARTIFACTS.md) and [Termux instructions](experiments/ui-k446-xr-producer/mobile.md). Do not automate phone actions or publish raw shader bytes, raw SWEETLOG or images.

## K446 hardware audit and K447 original runtime shader replay

[K446 result](experiments/ui-k447-runtime-replay/K446-result.md) independently verifies nine passing children and 14,745,600 matching lanes. The selected original Isrc AIR/NIR/FP16 Valhall binary validates at the actual FS address; IsrcCcl also validates; recorded VS ISA is corrupted and has a different address. All actual indexed input data fit the captured ranges. The exact op16 transform covers only row0 x126–151 (26 pixels) of a Load-preserved 192x192 RT0, so a full-image expected change cannot be assumed. Sampler0 is LINEAR/NONE/clamp-edge, bias buffer -16, actual FP16 txb and half sanitizer. The owner reports black from the beginning. Twenty-four SID1 matched handoffs have source/converted/mapped sparse fingerprints equal to independently calculated opaque-black tags. This does not establish full contents or scanout identity, and earlier black predates the selected draw.

[K447](experiments/ui-k447-runtime-replay/README.md) replays byte-verified original runtime AIR and specified captured arena offsets against a calibrated full-region oracle, with near-black, half source, sampler/bias/TXL, raw-sample, calibrated fullscreen, single-RT and nonfinite controls. The live path retains passive instrumentation with exact selected-code-size registry and single-write blob records plus early/late XR grid color statistics. No production fix without hardware evidence. The new private fixture inputs are generated from the exact authorized K446 capture and must never be checked in or published. See [mobile instructions](experiments/ui-k447-runtime-replay/mobile.md) and [artifact checksums](experiments/ui-k447-runtime-replay/ARTIFACTS.md).

## K447 hardware audit and K448 independent nonfinite/early-black investigation

[K447 result](experiments/ui-k448-nonfinite/K447-result.md) confirms eleven passing exact finite/raw controls and case9 only fails. All bad lanes are accounted for by 18456 full seed-retaining pixels; changed pixels match. Case9 exact selected FS bytes equal finite case7 and live Isrc, raw case10 preserves nonfinite values, case9 VS blob corrupt. First mismatch x128 is insufficient to classify tile behavior. Original half fast-add/exponent/MUX machine code remains intact; no production correction. Existing full-plane hash at69.424s for SID1 exactly matches calibrated RGB0/Affff plus zero row padding. SID3 later becomes dim; early black precedes the late producer and case9. Four prior sparse FP16 input read hashes match zero bytes, but no nonfinite word counts were recorded.

[K448](experiments/ui-k448-nonfinite/README.md) primary runs nineteen isolated exceptional/sanitizer comparisons with full lossless mismatch masks and bounded compressed actual outputs plus stripe and 16x16 block counts. Early passive provenance now begins before the original 72s trace gate, records accepted writer ledger, imports and native BO/view/attachment/submission evidence. The old optional post-fence diagnostic GPU transfer is disabled. The early-readback variant performs separately labeled bounded FP16 input/output probes, with no automatic offscreen sweep. Compare physical observations between variants. Preserve K441–K444 and finite K447. [Mobile commands](experiments/ui-k448-nonfinite/mobile.md), [private artifact checksums](experiments/ui-k448-nonfinite/ARTIFACTS.md). Do not publish raw modules, binaries, logs or images, or automate phone flashing.

## K448 historical visual regression and upstream audit

K448 primary/active build and the independent K447 audit were committed at `adf8938144fb0c2965739f1614846d6cca7aa923`. [Visual regression report](experiments/ui-k448-nonfinite/VISUAL-REGRESSION.md) verifies all 20 primary embedded boot packages from K429 to K448, with actual kernel/ADT/ramdisk component and APFS file comparison. The original K429 image and raw log are available and hash-verified; K429 visibly progressed through Home/Settings before freezing, but the late pixel observer expired. K430/K431 froze early with identical Gallium and diagnostic executable, K432 black after logo, K428 previously entirely black. This places the deterioration before table7 or native texture views and rules out a simple monotonic bisect assumption. The original K429 image was compressed without rebuilding; [checksums](experiments/ui-k448-nonfinite/ARTIFACTS.md) and [mobile commands](experiments/ui-k448-nonfinite/historical-mobile.md) include the four verified ZIPs. Next hardware step: exact K429 first, then K448 primary with the same unplugged gesture schedule and stock verification between; K448 active separately after passive evidence. Preserve all caches and record warm/cold differences. No automatic phone actions.

[Upstream report](experiments/ui-k448-nonfinite/UPSTREAM-UEFI.md) pins UEFI v0.8.0 `34f62f9b00028eab92c50f7224890354f31160e0`, release kernel `4c336d7265cf0d313dd166bf919f06334a38f964`, latest kernel `e0a081abc507a8856b09576efbfb901dfc7497de`. MTU3 is recognized but explicitly unsupported by UEFI USB recipe. Arcturus app drawable unstick excludes BackBoard; Qualcomm scanout and allocator changes are hardware-specific. Compare surface transaction/last-writer fences and lifetime semantically when live evidence supports it; the upstream single-ring assumption is unsafe for multiple Mali CSF groups. No upstream code imported or boot changes made. Hardware outcome, first actual upstream incorrect writer and relationship of nonfinite case9 to live pixels remain open.

## K448 result and K449 frozen-interval investigations

[Three hardware capture audit](experiments/ui-k449-provenance/K448-result.md) independently verifies K429 exact historical baseline now frozen and warm shader cache (547 disk/3 compiled vs historical 690/610). K448 passive 14 passing, case1 unchanged seed x>=128 OR y>=128 including finite stripe, case6 unchanged seed x>=128 AND y>=128, identical selected native VS/FS and RT state. Cases16–18 init error -4, tail1 with 510 recycled pages, old allocator hands out only individual recycled pages. Active startup readbacks zero/opaque boot clear, sparse bright logo-like samples, transparent private 92x48 BO176g1, constant 256x1 BO105g1 (not proof of failure). Zero observed nonfinite lanes, limited regions. Early writer ledger explicitly stops95s, so its gen56 at sample1211 is stale by instrumentation; actual new commands complete. All normal rendered frames remain stale; both runs repeat pre-conversion black/dim XR samples. DCS first12 cap explains incomplete brightness history: auto ramp begins in all three, K429 subsequent rise visible in log, K448 level1000 later beyond cap. No confirmed causal link to actual compositor failure.

[K449](experiments/ui-k449-provenance/README.md) separates passive frozen-interval producer/presentation trace and same-kernel active scissor readback from an allocator-only kernel correction and reordered isolated suite. Live pair uses read-only actual touch timestamp and brightness policy telemetry, no change to brightness policy; retained candidate and sample generations through225s. Allocator explicit contiguous recycled range selection and actual host test; preserve K441–K444. [Checksums](experiments/ui-k449-provenance/ARTIFACTS.md), [manual mobile procedure](experiments/ui-k449-provenance/mobile.md). Stock restored by owner after all prior tests; new hardware test pending. No automatic phone action. Keep all captures and binary artifacts private.

## K449 Late completed; mobile test-to-test update

[Late capture result](experiments/ui-k449-provenance/K449-late-result.md) independently verifies raw size/hash, five selected commands, 723 exact PLAN/EXEC keys, 10 retained surface records whose writer/sample/newest generations match but two stable sampled XR fingerprints persist. Owner observed sudden dimming, flicker and frozen Lock Screen. 149 retained brightness records show auto1/user1000/power1/cap1000 and mapped/raw3800–4084 during the retained ~99.75–109.71s interval. Actual physical scanout and full trajectory remain unverified. The owner deliberately left K449 Late installed (expected boot_a `4fdf20597ae022af626cebc6a46bc0e02958a98dd13ff64a988005437ddc4034`); no Codex phone actions. New [test-to-test workflow](experiments/mobile-lab/TEST_TO_TEST.md) requires an explicitly known previous full hash, re-verifies before write, retains stock-only default and stock rollback on all failed writes/readbacks. Verified successful-write receipt enables future transitions. Stock and all target checks and interactive recovery confirmation unchanged. Current stopping point is manual script installation, dry-run Late→Active, independent boot_a verification, Active hardware capture, then verified Active→Allocator, final stock restoration. Existing K449 images were not rebuilt or modified. Consolidated diagnosis awaits the remaining two captures.

## K449 consolidated result; K450 pre-build plan

Latest device state (owner report): Android running on K449 Allocator,
expected full boot_a SHA
`851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934`.
Both verified direct mobile transitions Late→Active→Allocator succeeded
with full independent readbacks. Leave installed image unchanged. No routine
stock restoration between successful experiments; retain previous-image
receipt verification, stock recovery, and independent fastboot recovery.
No automatic flash or reboot.

Read the [consolidated K449 hardware result](experiments/ui-k449-provenance/K449-consolidated-result.md)
and [K450 pre-build plan](experiments/ui-k449-provenance/K450-plan.md).
Codex independently verified all three exact private SWEETLOG files,
fixed records, 214 complete shader/buffer blobs and all 38 Allocator maps.
All 19 Allocator children initialized/completed; 15 pass, four fail.
Case2 retains all old upload pixels; case16 old upload 16032 pixels even
with distinct clear sentinel (seed=0); case9 raw sample also retains
old pixels. Every changed-to-expected pixel agrees with independent
half oracle; failures are four-lane exact old data. X edges align to
8 pixels, mixed predicted 32x32 tiles; actual FBD must be captured.
Identical original native shader bytes in passing/failing processes.
Allocator candidate resolves observed group-init exhaustion
under this workload only; no confirmed causal link to visual freeze.

Active actual command 165249276: op28 authentic indexed geometry
covers 1242x2688 in destination, including 6210 measured output pixels;
source sparse rows nonzero and target measured rows zero, but source
rows don't match exact sampled texels. Ops38/39 cover 64x192 BO598 g3
and feed op40 full 128x320 BO44 g6 all-zero output. Width gate excluded
BO598 readback; actual op40 source unmeasured. Later glass edge remains
incomplete. Late/Active matched all ten retained writer/sample/newest
generations each, yet XR fingerprints stable per SID; actual physical
scanout unverified. High retained DCS with dim/black content separates
brightness ownership from content failure. No speculative fix.

Source-level diagnostic lead: `lg_cleaned_seq` keyed by reused numeric
group slot; equal new/old sequence skips clean; unconfirmed clean still
advances sequence. Host decision model reproduced this ambiguity; no
hardware correlation established. Next implement K450 conditional
identical case2/16 repetitions, fresh/reuse and actual FBD/CSF plus
group-incarnation clean confirmation tracing. Separate GPU observer and
active live paired readbacks (including small BO598 analogue) from
passive trace. No changes to renderer/kernel or hardware image built
in this stage. Preserve K441–K444 validated fixes, allocator candidate,
caches, original artifacts and preexisting dirty files. Use private
workspace-file gzip/four-ZIP delivery for future approved images.

## K450 cache initialization milestone

[Checkpoint](experiments/ui-k450-completion/CHECKPOINT.md) and
[cache policy](experiments/shader-cache/README.md). The native writable
/var is ramfs restored by var_store, not Android-mountable APFS. COLD
default helper staged before launchd, archive/restore transaction and
storage guard validated on host. Native cache-only Gallium witnesses
cross-linked from exact verified K448 archive; signed helper bound to
that binary. Private components preserved. No hardware cold
verification, no K450 image yet. Resume at native completion and actual
FBD/isolated diagnostic implementation; preserve prior dirty state.

### K450 Isolated delivered

[Artifact manifest](experiments/ui-k450-completion/ARTIFACTS.md) and
[mobile instructions](experiments/ui-k450-completion/ISOLATED-MOBILE.md).
K450 Isolated image SHA 1ac8a90fc6e27231e048cf18012120144e4c3c7ac4c949c204234651fff72eee,
private verified gzip/four ZIPs in artifacts/.gpu-k450-isolated.XIK2LJ.
Host audits passed. Original completion policy maintained;
six independent group lifetimes then fresh/reuse pairs, actual FBD
descriptor, BO/maps, group incarnation and cache clean observations.
Automatic COLD is requested, hardware evidence pending.
Resume from [checkpoint](experiments/ui-k450-completion/CHECKPOINT.md)
for Passive and Active; reuse exact shared signed Gallium and verified
live kernel, old allocator kept. No Codex phone actions.

### K450 Passive delivered

Image aca20f609f2380864980bc0a5cd1a07d8331817a5cd6da79ac495e2ecd1ee675,
private artifacts/.gpu-k450-passive.Pbikll. Exact K449 Late old allocator,
same common Gallium/cache and live kernel. Six relative phases, writer
generation/fingerprint counts, first repeated sampled incidents and
normal brightness reads; no extra GPU transfers. Offline gate passed.
Verified [mobile instructions](experiments/ui-k450-completion/PASSIVE-MOBILE.md)
and [manifest](experiments/ui-k450-completion/ARTIFACTS.md).
Active targeted readback build/validation is current next milestone.

### K450 Active delivered; await hardware evidence

Image 95d062c9e8630eb61234e9397417b797529edd5833f9705ec50e4a0541865e16
in artifacts/.gpu-k450-active.iIendI. [Complete K450 manifest](experiments/ui-k450-completion/ARTIFACTS.md),
[Active mobile procedure](experiments/ui-k450-completion/ACTIVE-MOBILE.md),
[checkpoint](experiments/ui-k450-completion/CHECKPOINT.md). All three
private packages delivered and exact reconstruction shell procedures
verified. Active chooses one late valid actual Isrc-to-Ccl edge with two
small producers and matching glass consumer; complete small/Ccl/mip
data and targeted source/destination footprints, separate observation
budgets. CPU oracle and 18 mock full payload records validated, hardware
pixels and verified cold state pending. Same signed Gallium and native
pre-launchd COLD mechanism in all variants; old allocator for both
live variants. Future experimental images default COLD via reusable
cache stage, WARM/RESTORE via verified mode repack. No device action.
Next read owner logs, not another speculative build.

### K450 hardware complete — K451 preparation

Read [hardware audit](experiments/ui-k451-investigation/K450-results.md)
and [K451 gates and test order](experiments/ui-k451-investigation/K451-plan.md).
All three displays stayed frozen. COLD failed before snapshot creation
in all three. No current partition identity inferred from log order.
The group-incarnation skip is reproduced separately from the run-7
userspace crash and both live freezes. Active Isrc geometry covers
the full target in union, but source taps and fragment survival remain
unknown. Batch 3716 is the XR source, not the small target.

Private checkpoint artifacts/.gpu-k451.ukbrbA contains results,
final-results, completion and stage1 compiler objects. Use only bounded
SWEETLOG decoding. Standalone string dumps include stale tail bytes.
K450 images remain archived. No outstanding build. The cache guards,
marker errors, strict cold verifier, native candidate test and K451
plan are prepared. Next implement/validate the cache accounting witness
in a fresh stage, then isolate matched live producer probes from the
kernel A/B. No automatic device operations or production change.

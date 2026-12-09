# Lapis GPU on the iOS 27 track (Mali-G615 MC2)

Started 2026-11-30 at the user's request: backboardd's software renderer (CoreAnimation's OGL path) aborts on
`push_surface` (ogl-context.cpp:1309) on Settings' sound pages and when an app is swiped away, and each abort takes the
sound, Settings and the screen with it (device/lapis_ios27_plan.md, k41). hakios's iOS 27 path draws CoreAnimation with
Metal; the software renderer is their QEMU/debug road.

## What exists

- **iOS 16 (frozen, tag `ios16-final`)**, all on the phone (memory `lapis-gpu`, device/lapis_gpu_plan.md,
  device/lapis_metal_plan.md):
  - kernel: `device/xnu-lapis/driver/LapisGPU.cpp` (IOKit service, panthor-like requests, VMs on AS2..5, groups on
    CSG1..7, 20 ms polling, no IRQ line), GPU power-on through GPUEB, CSF firmware `build/gpu/mali_csffw.bin`
    (pulled from the phone, not in git) loaded by the packer (`--gpufw`, PA 0x43800000);
  - Mesa 26.3.1 gallium panfrost built for iOS (`tools/mesa/build-mesa26-ios.sh`), `liblapis_gallium`;
  - `tools/lapis_metal/LapisMetal.m`: an MTLDevice over gallium -- blits, compute (hakios's AIR->NIR front end ported
    to Mesa 26 NIR), render passes, textures, samplers, blending (m3..m6); CoreAnimation started (m7).
- **hakios on iOS 27**: `components/metal/plugin/plugin/HakiosMetal.m` (Metal objects) and `HakiosMetalCA.m` (10 000
  lines of CoreAnimation-on-iOS-27 glue) over a C interface, `include/hakios-metal/hakios_metal.h` (135 functions:
  device, buffers, textures, samplers, libraries, programs, command buffers, copy/fill/dispatch/draw, completion),
  implemented for Adreno in C++ (pm4/a6xx) over the kernel's HakiosGPU.

## The road: hakios's upper half, our lower half

Keep `HakiosMetal.m` + `HakiosMetalCA.m` as they are (iOS 27's CoreAnimation is solved there) and give them a Mali
backend: `hakios_metal.h` implemented over Mesa panfrost, from what LapisMetal.m already does.

1. **G1 -- the kernel.** LapisGPU into xnu-12377 (an apply.py edit, as the other lapis drivers): power, CSF firmware,
   GLB/CSG, the test stream at boot, then the IOKit service and its user client. Firmware delivery without the
   packer's fixed PA (it collides with the two RAM disks, which is why images are built with LAPIS_NO_GPUFW=1): put
   `mali_csffw.bin` in the small image (root26-darwin-tree) and read it when the GPU is first opened, or a free PA
   above the RAM disks. Boot-arg `lapisgpu=1`. Done when: the boot self-test passes on the phone, iOS unaffected.
2. **G2 -- Mesa for iOS 27.** Build Mesa 26 panfrost as arm64 for the 27 SDK (ld64.lld, chained fixups, pac_strip,
   as hakios's userland), `liblapis_gallium.dylib` in the small image. Done when: a test program clears and reads
   back through gallium on iOS 27.
3. **G3 -- the backend.** `hakios_metal.h` over gallium/panfrost: device and buffers first, then copy/fill, dispatch
   (AIR->NIR->panfrost), textures/samplers, programs and draw, from LapisMetal.m's code. Build HakiosMetal with it
   (metal.sh's flow). Done when: hakios's `metal_compute_test` passes on the phone.
4. **G4 -- CoreAnimation.** `metal=1` for backboardd as hakios runs it; IOSurface-backed textures; HakiosMetalCA.m's
   paths. Done when: the home screen is drawn by the GPU and Settings' Sounds page / swiping an app away no longer
   abort backboardd.

Risks: G1's firmware delivery; G2's build against the 27 SDK; G3's breadth (135 functions, but most are thin and
LapisMetal.m has the hard ones); G4's IOSurface and anything HakiosMetalCA.m assumes of an Adreno.

## Progress

- **2026-11-30, G1 step 1 works (k42, build26, log from the phone):** `GPUEB power-on 6 x100us, GPU_ID 0xb8a31030,
  MMU_FEATURES 0x2830`; firmware from the ADT, 7 sections; MCU boot, interface 0x2050000, 8 groups; `300 streams: 300
  ran, avg 22 us, worst 80 us`; checks at 1/10/30/60/120 s all ran, 0 faults; `up, servicing events every 20 ms`;
  iOS boots normally. The 310 KB ADT is fine.
- Local kernel builds (2026-11-30): the user's clang/lld 20 in ~/.local/opt/llvm-20 (source its env.sh, LD_LIBRARY_PATH
  usr/lib/x86_64-linux-gnu) built the whole kernel in ~/xnu27-local (XNUDEPS = reference/xnu-12377-hakios-deps,
  DARWIN_SDK = reference/sdks/iPhoneOS16.5.sdk), but linked by ld64.lld it must not be booted (no -image_base /
  -segaddr / -segment_order). theos' Linux toolchain (ld64-609) is now in ~/theos/toolchain/linux/iphone: next local
  build with THEOS=~/theos TOOLCHAIN=cctools. GitHub's macOS arm64 runners were short (jobs cancelled after 15 min
  unassigned): rerun them.
- G1 step 2: k43 (build27: LapisGPU.cpp in iokit/Kernel, started after the core's self-test; its own self-test of
  the panthor calls; lapisgpu=1). Sent to the user to flash.
- Local kernel linked by theos' ld64-609 (18.8 MB) vs GitHub's (Xcode's ld, 20.3 MB): same 18 segments, but the
  order differs (local: __DATA and __BOOTDATA right after __TEXT_EXEC, __KLD/__LAST/__LASTDATA_CONST at the end) and
  __PRELINK_TEXT is not at 0xfffffff004004000: ld64-609 does not apply all of -segment_order / -segaddr. Not
  booted; trust it only after a boot test. GitHub stays the source of flashed kernels until then.
- **2026-11-30, G1 done (k43, log from the phone):** after the core's 300/300, `LapisGPU: self-test`: VM, buffers,
  group, `200 streams CALLed from kernel memory: 200 ran, avg 37 us`; the deliberate fault on AS2 (`store to an
  unbound address: wait -2, group fatal 1`) stays in its group and `new group 1 after the fault: 10/10 ran`; `the GPU
  is there for programs (panthor requests)`; checks to 120 s fine (the one fault is the test's). Boot to the screen
  unchanged (~45 s, lapis tick 20, as k38..k42).
- G2 first try, k44 (build27 kernel): no Mesa rebuild -- the last iOS 16 build (lapis-mesa26 run 45821783209,
  Mesa 26.3.1 gallium panfrost, liblapis_gallium.dylib + lapis_galliumtest) repointed to /hakios/lib with theos'
  install_name_tool, its header marked arm64e as hakios does for ld64.lld output, signed ad hoc, in
  root26-darwin-tree (lib/, bin/) and run from rc.jobs. mkapfs -z keeps the small image at 4.7 MB; Android moves to
  0x1e00000. The test logs through LapisGPU request 0x7f into the kernel's log.
- k44 on the phone: **Mesa runs on iOS 27** -- `gallium: screen in 96 ms: Mali-G615 MC2 (Panfrost) / Mesa / Arm`, a
  tiler heap, clears fenced (100 clears, 248 us each). But every readback is one clear behind: 00000000 for the
  first, the first clear's ffff8000 after the second and after 100 more and a green. UCI is on (EL0 dc civac
  works) and the cache syncs ran after every wait. iOS 16 read right -- on 4 A55s (cpus=4). k44c4: the same image
  with --cpus 4 / cpus=4, no lapisbig, to see whether the A78s matter.
- The readback lag: the ring's post-job FLUSH_CACHE2 uses flush ID 0, which Mali skips once a newer flush exists, so
  the job's writes can still sit in the L2 when its number is stored (k44: one behind on 8 cores; k44c4 on 4 A55s:
  two right, the last behind). Fix: lapis_gpu_group_wait cleans L2+LSC by GPU_CMD (0x23304) and waits for
  CLEAN_CACHES_COMPLETED when it first sees a group's submission done. k45L = that kernel built locally (theos
  ld64, incremental build 4 s) -- the first boot test of a local kernel; GitHub's (run 46481819105) as k45 if not.
- **k45L boots: local kernels work** (`Darwin Kernel Version ... oshahin:xnu27-local/BUILD/obj/...`, theos ld64-609,
  despite the segment order differing from Xcode's). Local builds replace GitHub from now on (incremental: seconds).
  The cache clean (15-17 us each) fixed the first two readbacks on 8 cores; the green after 100 clears still reads
  ffbf4000: another path waits short.
- Still open after the clean: in the test's loop (100 clears, each fenced, no readback), the green that follows
  reads ffbf4000 = clear 98's colour (the loop alternates (0|1, .25, .75)): two behind, only after a run of quick
  submissions. Next diagnostic needs a Mesa change (read twice, a pause and a sync between: still being written,
  or a stale copy) -- the Mesa build is macOS CI's (tools/mesa/build-mesa26-ios.sh).
- k46 (Mesa run 46485521077, the test reads more): after the loop with nothing new, clear 99's ffbf40ff (right);
  the green clear then reads ffbf40ff, and again 100 ms later after a whole cache sync: the green never reaches
  memory -- not a stale copy, not late writes. k47: lapis-drm's submission trace on from there.
- **Local Mesa builds (2026-11-30):** `tools/mesa/build-mesa26-linux.sh` builds the same liblapis_gallium +
  lapis_galliumtest on this Linux machine in ~5 min (MESA_KEEP=1: incremental): native mesa_clc / vtn_bindgen2 /
  panfrost_compile from LLVM 20 + libclc + SPIRV-LLVM-Translator + SPIRV-Tools + libdrm headers, Ubuntu debs unpacked
  without root and merged with ~/.local/opt/llvm-20/usr into ~/.local/opt/mesa-host (.pc prefixes rewritten), meson
  and ninja in ~/.local/opt/mesa-venv; iOS cross build with that clang 20, the iPhoneOS 16.5 SDK and theos' ld64
  (-fuse-ld in link args only: in the compile flags it fails meson's probes). `tools/mesa/lapis27_mesa_adapt.sh`
  repoints, marks arm64e, signs and installs it into root26-darwin-tree. k47 = k45L kernel + the local Mesa (with the
  k47 trace patch) -- also the first boot test of a locally built Mesa.
- k47 on the phone: the locally built test died at launch, `dyld[45]: bad bind opcode 0x00` -- theos' ld64-609 wrote
  LC_DYLD_INFO_ONLY binds, and iOS 27's dyld does not take them in a header marked arm64e (CI's Xcode ld writes chained
  fixups). build-mesa26-linux.sh now links with `-Wl,-fixup_chains` (both files LC_DYLD_CHAINED_FIXUPS); its next boot
  test is k48. k47b = k47 with CI's Mesa (run 46488471157) for the trace.
- **k47b (CI Mesa) found it:** the trace says `submission 0 completed` -- lapis-drm got number 0 for its submission.
  After each submit it asks the group's last number (LapisGPU request 0x7d with seq 0, timeout 0), and the kernel also
  waited (no time) on that number: "not done yet" returned kIOReturnTimeout, and MIG drops a failed reply's out-data,
  so Mesa got seq 0 -- a fence that is always done -- for every submission the GPU had not finished at once. Mesa read
  back and reused buffers (its command streams too) while the GPU still ran them: the readback lag since k44, and
  after the 100 quick clears nothing ran any more (green, triangle, 100 frames all ffbf40ff). Fix (LapisGPU.cpp): seq 0
  only answers the number, always successfully. k48 = that kernel (local, 5 s) + CI's Mesa.
- **2026-11-30, G2 done (k48, log from the phone):** real numbers (`submission 104 completed`, 105..109); after the
  loop clear 99's ffbf40ff, then the green ff00ff00 at once and 100 ms later; the triangle's first draw center
  ff0000ff, corner ffff8000 (both right); 100 frames (clear + coloured triangle) fenced, center ff80403f; no faults.
  Mesa 26 panfrost clears, draws and reads back right on iOS 27. Open for later: 89 ms per triangle frame (clears
  were 0.3 ms) -- look at it when G3/G4 draws for real. Next: G3, hakios_metal.h over panfrost.
- **G3 begun (2026-11-30).** hakios has two Metal roads: `hakios_metal.h` (C++ straight onto the Adreno, what
  HakiosMetalCA.m -- CoreAnimation on iOS 27 -- calls: 136 of its functions) and `rwa_*` (tools/mesa/air/air_metal.c,
  generic gallium over a freedreno screen). Ours: liblapis_gallium already exports `lapis_gpu_*` (buffers, copy/fill,
  fences, .metallib, compute with constants, dispatch, textures, samplers, render, draws -- what LapisMetal.m used on
  iOS 16), so `hakios_metal.h` is a plain C adapter over it, no Mesa rebuild:
  `tools/lapis_metal/lapis_hakios_metal.c`. Step 1 serves device, buffers, libraries, kernels (+constants, resources),
  queues and command buffers (copy, fill, buffer-only dispatch, commit in order with callbacks on the queue's thread,
  wait, status, error, append); everything else refuses by name. Check: `tools/lapis_metal/lapis_hmtest.c` calls it
  directly (no Metal.framework, no metal=1: iOS's drawing untouched) -- fill, 500 000-byte copy, hakios's fill_id
  (AIR, MIT, tools/lapis_metal/kernels) over 1024 threads, 40 command buffers' callback order, a refusal.
  `tools/lapis_metal/build-hmtest.sh` builds it here (LLVM 20, theos ld64 -fixup_chains). hm1 = k48 kernel + CI's
  Mesa + lapis_hmtest in rc.jobs in place of the gallium test.
- **hm1 on the phone: G3 step 1 passes (0 failures).** `device in 130 ms`; fill 64 KiB 0 wrong (2 ms); copy 500 000
  bytes 0 wrong, nothing outside (0.5 ms); fill_id compiled on the phone in 13 ms (resources: device buffer 0,
  constant buffer 1), 1024 of 1024 words right (0.7 ms); the missing [[buffer(1)]] refused by name, the command buffer
  in error; 40 command buffers completed, callbacks in commit order (4.9 ms); 0 bytes left allocated. Also the first
  binary linked here with theos ld64 -fixup_chains that ran on iOS 27: the local Mesa build's linking is right too.
  Next, step 2: textures, samplers, clears, draws, blits and IOSurface textures over lapis_gpu_tex_* / render_new2 /
  draw2 (what HakiosMetalCA.m needs to draw), then HakiosMetalCA.m built against the core.
- G3 step 2 written (hm2): textures (1D/2D, levels, replace/read of level 0 through lapis_gpu_tex_write/read: the
  GPU's rows are not mapped into the process, so texture_contents is NULL), samplers, programs (render_new2 with
  constants, blending and vertex descriptors; recompiled on the next draw after a change, the old shaders kept for
  draws already recorded), draws (plain, instanced, indexed) into colour attachment 0 -- each a whole pass:
  pass_begin + viewport + scissor + blend colour + draw2 at commit --, clear passes, same-size blits (tex_copy),
  mipmaps. Refused by name: depth/stencil, attachments past 0, culling, visibility, indirect, scaling/rotated blits,
  IOSurface (step 3: the kernel has to map a surface for the GPU), compressed/multisample/3D/array/cube/views,
  linked functions, no-fragment pipelines, specialisation. The test adds a texture round trip, a 16x16 blit, a clear,
  hakios's tri_flat (first triangle; then the square with a scissor over a Clear) and a depth-attachment refusal.
- hm2 on the phone: step 1's checks pass again, and the new texture round trip (0 of 4096 wrong), the 16x16 blit
  (0 wrong, nothing outside touched) and the clear (0 of 4096 not red) pass; then the test died making tri_flat's
  program: liblapis_gallium's stage_new reads `strstr(entry, "fixed_")` and hakios_metal.h's programs come from
  bitcode alone (entry NULL). Fix in lapis_target.c (patches26/0001, hunk +6): no name given -> the module's own
  entry point's (info.entry_point). hm3 = that Mesa built here (incremental, 13 s; the first locally built Mesa to
  boot) + the same test.
- **hm3 on the phone: G3 step 2 passes (0 failures)**, with the first locally built Mesa (chained fixups) booted:
  everything of step 1; texture round trip 0 of 4096 wrong; blit 0 wrong, nothing outside; clear 0 of 4096 not red
  (1.1 ms); tri_flat's program made in 7 ms; its first triangle: inside (2,61) ff804020, outside (61,2) ff0000ff
  (1.5 ms); the square under a scissor on the left half: 0 of 2048 wrong each side; a depth attachment refused by
  name; 40 command buffers in order; nothing left allocated. The usual 16 background crashes (fileindexerd etc., as
  k46..hm2). Mesa is built here from now on. Next: step 3 -- IOSurface textures (the kernel maps a surface's pages
  into a GPU VM; LapisGPU import) -- and HakiosMetalCA.m built against lapis_hakios_metal.c.
- G3 step 3 written (hm4), IOSurfaces: LapisGPU request 0x7c (struct lapis_surface, hakios's kHakiosSurface's 40
  bytes): MiniIOSurfaceCopy, the pixels (s->memory from its second page, round_page(allocSize)) as a buffer of the
  client -- same handle while open, the surface held until GEM close, 0x7e syncs it through the kernel view
  (s->kbase + page), the program's mapping cacheable as everyone else's; surfaces around a program's own memory
  (IOSurfaceAddress: icons) refused for now. lapis-drm: lapis_drm_surface() -> handle + a prime fd (a /dev/null dup)
  that drmPrimeFDToHandle and lapis_drm_prime_size answer once; every cache sync also syncs the imported surfaces
  through the kernel. Mesa (patches26/0001, regenerated per file from the tree): panthor_kmod_bo_import on Darwin
  takes lapis-drm's size and leaves the BO un-IMPORTED (its own syncobj, no dma-buf sync); lapis_target.c's
  lapis_gpu_tex_from_surface() imports it linear at the surface's offset and row bytes. hakios_metal_texture_new_iosurface
  over it. Test: a 64x64 BGRA IOSurface filled green by the CPU, read on the GPU side, tri_flat drawn into it, read
  back through IOSurfaceLock.
- hm4 on the phone: everything up to step 2 passes again; `LapisGPU: surface 1144 as buffer 23: 64x64 'BGRA', 256 a
  row, offset 0, 16384 bytes`; the texture over it made and the GPU side reads the processor's green (0 of 4096
  wrong) -- import and caches right. Then the test crashed (EXC_CORPSE, pid 45) between making the BGRA8 program,
  the draw into the surface, the wait and IOSurfaceLock. hm5 = the same with a checkpoint line between each, and
  systrace=1 systrace_name=lapis_hmtest for its crash report.
- hm5 on the phone (checkpoints, systrace): no crash this time; the program for BGRA8 made, the draw recorded, but
  the commit took 10 s and `MESA: error: panfrost_batch_submit failed: 101` (ETIME): panthor's submit waits on each
  BO's syncobj at its sync point, 0 for a fresh one -- a private BO's syncobj starts signalled
  (DRM_SYNCOBJ_CREATE_SIGNALED), the import's unsignalled (a container for the dma-buf's sync file), so with the
  surface treated as a private BO the wait never came true and lapis-drm gave up after 10 s; nothing drawn (the
  surface still all green, read through IOSurfaceLock). Fix (patches26/0001): the Darwin import signals the syncobj.
  hm6 = that Mesa + hm5's test, no systrace.
- **hm6 on the phone: IOSurfaces pass (0 failures).** `LapisGPU: surface 1234 as buffer 23: 64x64 'BGRA'`; the GPU
  side reads the processor's green (0 of 4096 wrong); tri_flat drawn into the surface in 2 ms; read back through
  IOSurfaceLock: (2,61) ff204080, (61,2) ff00ff00, 1953 of 1953 inside right, 1953 of 1953 outside green; all of
  steps 1-2 again; 40 command buffers in order; nothing left allocated. The GPU draws into iOS's own surfaces, the
  road CoreAnimation draws the screen by. Next: HakiosMetalCA.m (hakios's CoreAnimation plug-in) built against
  lapis_hakios_metal.c + liblapis_gallium, then G4 (metal=1 for backboardd).
- G3 last step (hm7): HakiosMetalCA.m + ca_paths.c built as hakios's metal.sh builds them (xnu-clang arm64e, theos
  ld64, pacstrip, ldid) over lapis_hakios_metal.c + liblapis_gallium in place of libhakios-metal.a and its Mesa:
  `tools/lapis_metal/build-hakiosmetal.sh`, 478 KB, nothing undefined; in the small image as lib/HakiosMetal.bundle.
  hakios_metal_library_type now reads each function's TYPE tag off the .metallib's list. The plug-in shows its
  device to backboardd only (or metal_procs=/metal_all=1) and Metal finds it only when IOAcceleratorES carries
  MetalPluginName/ClassName (metal=1), so the check loads the bundle and makes the device as Metal does
  (-initWithAcceleratorPort:, as hakios's metal_plugin_test), no metal= at all: `tools/lapis_metal/lapis_mtltest.m`
  -- buffers with a blit copy and fill, an in-memory .metallib (hakios's layout) of fill_id + tri_flat_vs/fs and the
  three functions' types, fill_id's compute pipeline with -setBytes:, a render pipeline into a 64x64 RGBA8 target
  cleared red, tri_flat's first triangle, getBytes:. Run from rc.jobs in place of hmtest.
- hm7 on the phone: the plug-in loads in 38 ms, HakiosMetalDevice registered as a subclass of _MTLDevice; its init
  refuses any process but backboardd: `lapis_mtltest is not shown the device: the window server is (metal_all=1:
  every process; metal_procs=NAME,NAME: those too)`. hm8 = the same image with boot-arg metal_procs=lapis_mtltest
  (safe: without metal= Metal finds the plug-in in no other process).
- **hm8 on the phone: Metal.framework over the Mali.** The device made through the plug-in (`Adreno (hakios-metal,
  chip 0xb8a31030)` -- hakios's name string, the GPU id ours), MTLDevice 1; buffers: blit copy + fill, 0 of 100000
  wrong; the in-memory .metallib opened, its three functions with Metal's types (kernel 3, vertex 1, fragment 2);
  fill_id's compute pipeline made in 27 ms and dispatched through MTLComputeCommandEncoder with -setBytes:, 1024 of
  1024 right. Then making the render pipeline aborted in Metal itself: -[_MTLFunctionInternal
  functionConstantsDictionary] -> readFunctionPublicOrPrivateMetadata "Invalid library file/data (unexpected end of
  file)": the test's .metallib had no metadata sections. A real one of the 27.2.1 image (usr/libexec/default.metallib)
  has, per function, `08 00 00 00 ENDT` in both the public (header 0x28/0x30) and private (0x38/0x40) sections, OFFT
  section-relative; the test now writes that. hm9.
- **2026-12-01, G3 done (hm9, 0 failures):** hakios's CoreAnimation Metal plug-in over the Mali, driven through
  Metal.framework on iOS 27: device (MTLDevice), buffers (blit copy + fill, 0 of 100000 wrong), a .metallib opened
  with Metal's function types, fill_id's compute pipeline (1024 of 1024 right), and a render pipeline (`linked vs+fs
  for pixel format 70`, made in 31 ms): a pass cleared red and tri_flat's first triangle, read with getBytes: 1953 of
  1953 inside right, 1953 of 1953 outside red. Next, G4: metal=1 for backboardd. What CoreAnimation will ask that the
  core still refuses (to meet one by one in G4): IOSurfaces around a program's own memory (icons), scaled and rotated
  blits, compressed / multisample / array textures, views, depth and stencil, more colour attachments, linked
  functions, pipelines without a fragment function, specialisation; and the 89 ms per frame seen in G2's test.
- **G4 begun (2026-12-01).** The phone's system image (sha ebb6ecec) already links
  /System/Library/Extensions/HakiosMetal.bundle -> /hakios/lib/HakiosMetal.bundle; with boot-arg metal=1 hakios's
  MiniIOMobileFramebuffer publishes MetalPluginName/ClassName on IOAcceleratorES and the plug-in shows its device to
  backboardd. lapis_hakios_metal.c now prints each kind of refusal once (up to 80 a process) to stderr, which is the
  log for a launchd job: the list of what CoreAnimation asks and the core does not serve yet. g4a = hm9's kernel and
  Mesa + that plug-in, metal=1, no test in rc.jobs, no systrace (userabort lines come without it).
- **g4a on the phone (metal=1):** a long load, then a black screen with the small squares. backboardd took the
  plug-in (`device: ... on IOAcceleratorES`), made its pipelines (pixel formats 70, 71, 80, 81, vertex descriptors,
  function constants) and never crashed -- but every draw was refused, `colour attachments past 0 are not served`
  (15 203 draws, 372 clear-only passes): CoreAnimation's passes carry up to three attachments (2 is the path
  renderer's mask, ca_paths.h CA_PATHS_MASK). Also refused, rarely: a texture over a buffer (110), a 3D texture (11),
  a compressed texture (1). g4b: multiple colour attachments -- liblapis_gallium's lapis_gpu_pass_begin2 (up to 8,
  each with its own Clear; the pass as big as the smallest), render_desc rt[8] (independent blend, write masks; an
  attachment the fragment function does not write is left alone: color_writes from outputs_written), and
  lapis_gpu_render_color_writes; the core passes the pass's attachments and blend_at through.
  tools/mesa/regen-patch-file.sh rebuilds one file's section of patches26/0001 from the tree and checks it.
- **g4b on the phone:** black again, but the draws went through (only 110 draws + 111 clears refused, all for a mip
  level past 0; textures over buffers 62, 3D 10, compressed 1). backboardd never crashed; the log ends at tick 95.
  Why black: hakios's display (MiniIOMobileFramebuffer show()) waits for a surface's `drawn` mark -- set by their
  Adreno driver per submission, waited in BoardGPU.cpp MiniIOSurfaceDrawn -- before it copies the surface to the
  panel with the CPU; LapisGPU sets none (a CSF submission names no buffers), so the copy came at once, before the GPU
  was done, through cache lines still holding the surface's first zeros. Also slow: lapis-drm's cache sync cleans
  every mapping (35-41 MB) on every sync, 3.3 ms x 11 650, and each sync asks the kernel to sync every imported surface
  (0x7e, ~1 ms x 23 000) -- to cut next.
- g4c: apply.py 16 -- MiniIOSurfaceDrawn first calls lapis_gpu_surface_drawn (lapis_gpu.c): every LapisGPU
  submission made so far done (the core submits at commit, the render server swaps after), then the surface's lines
  cleaned and invalidated (flush_dcache64 over kpixels, allocSize). And mip levels as attachments
  (lapis_gpu_pass_begin3, levels per attachment, the pass the smallest level's size).
- **g4c on the phone:** black, the boot squares only. No draw refused now (only textures over buffers 428, 3D 26,
  compressed); the display swaps the window server's surfaces 1 and 3 (185+ swaps) and LapisGPU imports them -- but
  as `1242x2688 '&w4a', 9984 a row`: with Metal, CoreAnimation draws the screen in MTLPixelFormatBGRA10_XR (552:
  8 bytes a pixel, ten bits at the top of sixteen, 0.0 = 384, 1.0 = 894), where with its software renderer (hm9)
  the same surfaces are 'BGRA'. liblapis_gallium stores 550-555 as half floats; the display reads them in Apple's
  packing (1.0 -> 240, below zero): black, every frame drawn. backboardd restarted once near the end (pid 36 -> 578).
- g4d: tools/lapis_metal/lapis_metal_quirks.m (built into the bundle) answers -supportsExtendedXR10Formats NO on
  HakiosMetalDevice, said once in the log, so the window server keeps to BGRA8. If it still picks 552: encode XR in
  the fragment output (y = 0.37503 + 0.49806 x into a 16-bit unorm, blending stays right for factors summing to 1).
- g4d on the phone: the same black. backboardd asked -supportsExtendedXR10Formats (answered NO, logged) and still
  drew the screen surfaces in '&w4a' (552): the choice is not that question's.
- g4e: XR written as Apple stores it. liblapis_gallium keeps 552/553 as R16G16B16A16_UNORM (8 bytes, Apple's
  bytes); a pipeline whose attachment is XR (render_desc rt_format, the core gives attachment 0's) has its fragment
  output encoded by a NIR pass (xr_encode_instr): B and R swapped, y = A x + B with A = 510*64/65535, B =
  384*64/65535 (the unorm16 store puts 384 + 510 x in the top ten bits); B times alpha when the attachment blends
  premultiplied (source factor One), so blending keeps to the encoding; clears of XR attachments encoded the same.
  Not yet: sampling an XR texture (it reads the encoded values).
- **g4e on the phone: still black -- and the reason is the display, not the GPU:** MiniIOMobileFramebuffer show()
  draws only layers of 4 bytes a pixel (`bytesPerElement == 4`); the window server's '&w4a' surfaces (8 bytes) were
  passed over whatever the GPU wrote, g4c to g4e. g4f: apply.py 17 -- an '&w4a' layer is converted (a 1024-entry
  table, 384 -> 0, 894 -> 255, clamped) into a kernel BGRA surface kept while the size stays, then drawn as any;
  with g4e's Mesa and plug-in (XR written in Apple's encoding). From now on every image carries lapissound_chime=0
  (the user: the boot chime is annoying).
- g4g = g4f + lapis_sound.c: lapissound_chime=0 now cancels the 1 kHz test tone entirely (before, it only waited for Darwin's first sound and played then).
- g4g on the phone: the test tone gone; still black. The display's XR conversion never ran (no 'XR10 layers ... drawn through a BGRA copy' line): a condition other than the FourCC refused the window server's surfaces (bytesPerElement or planeCount as the maker gave them). g4h: only the FourCC and the rows are checked, and a refused XR surface's numbers are logged (the tree's MiniIOMobileFramebuffer.cpp restored from hakios and both edits of apply.py 17 applied again).
- g4h on the phone: the boot squares gone (the display drew a picture: the kernel console stops at the first), the panel black. No conversion line in the log (it was IOLog), no refusal. g4i: the conversion says (printf) its first six frames: samples not black of every 16th pixel, the raw XR value and its 8-bit conversion in the middle, an eighth down, the corner -- to tell black drawn by the GPU from an encoding mismatch.
- **g4i on the phone:** the display's XR conversion runs (`XR10 layers (1242x2688) drawn through a BGRA copy`), and the window server's first six frames hold 0x6000 in every channel of every sampled pixel: XR's exact 0.0 (384 << 6) -- the GPU's clear, encoded right, reaching the panel; nothing drawn over it in those frames (perhaps the boot's own black frames). g4j: frames 1-3 then every 30th measured (up to 40); the core says every 300 command buffers what ran (copies, fills, dispatches, draws, clears, blits, errors, pieces left out) and the first 24 draws into an XR target (program writes, blend, viewport, scissor, vertices, buffers, textures, attachments).
- **g4j on the phone: found.** 750 frames measured, all XR 0.0 (clear only); the core ran 6010 draws in 300 command buffers, no errors, nothing left out -- and every draw into the screen said `writes 0`: liblapis_gallium took a fragment function's colour outputs from nir->info.outputs_written right after air_to_nir, which is not gathered yet there, so since g4b (multiple attachments) every attachment's write mask was 0 and no draw wrote anything (G3's tests predate it). g4k: the colour writes from the output variables (nir_foreach_shader_out_variable).
- **2026-12-01, g4k on the phone: the lock screen, drawn by the Mali** -- odd colours, and a swipe does not unlock.
  Screen pixels now real (middle B 893, G 713, R 653 in XR ten bits), 23 367 draws in 600 command buffers, no errors,
  ~15 frames a second. The odd colours: CoreAnimation's materials (blur, vibrancy) read the screen back, and g4e's
  Apple packing read as plain colours shifts every such layer. The slowness: lapis-drm cleaned every mapping at every
  sync (4 ms over 89 MB x 10 700) and synced every imported surface through the kernel (0x7e x 31 000, 0.6 ms) --
  about 60 s of an 80 s boot. Also refused: an IOSurface of 1248 bytes a row (not 64-aligned for panfrost's strict
  import), pixel format 204 (ASTC 4x4).
- g4l: the XR formats half floats again (exact to draw, blend and sample; no encoding), the display converts '&w4a'
  as half floats (a 65 536-entry table, integer arithmetic); lapis-drm no longer cleans its write-combined mappings
  and syncs imported surfaces only before a submission; LapisGPU's 0x7e syncs a surface only when its seed moved (or
  every 64th time).
- g4l on the phone: black again; the log is 32 000 lines of lapis-drm's call statistics -- one process (2 surfaces, 92 buffers: the first frame) in a wait loop, 62 million 0x7d calls of 3 us; whatever began it was overwritten. The one GPU-side change from g4k: the screen as RGBA16F with real writes, never tried before (g4c/g4d wrote nothing) -- blending into an FP16 attachment beside two others is the suspect. g4m: 552/553 as RGBA16 UNORM (as g4k, which drew) holding plain 0..1 colours, no encoding; the display reads each channel's top byte; lapis-drm's statistics only for the first 20 000 calls, then every million. Kept from g4l: no cleaning of write-combined mappings, surfaces synced before submissions only, the kernel's seed check.
- g4m on the phone: black; the kernel says `CSG1 CS0 ... fatal 0x49` (panthor's CS_INSTR_INVALID) on the first frame, then every wait returns at once. The mappings are cacheable on this port whatever LapisGPU asks (lgNewMemory: write-combined panicked here, v44): without lapis-drm's dc civac the GPU read command streams still in the CPU's caches -- g4l's hang and g4m's fatal. g4n: every mapping cleaned and invalidated again at every sync (as g4k); kept: imported surfaces synced before submissions only, the kernel's seed check, the screen as plain unorm16.
- **2026-12-01, g4n on the phone: the HOME SCREEN drawn by the Mali, touch works** -- the lock screen first did not
  take a swipe, backboardd crashed, came back, then touch unlocked into the home screen; it keeps crashing when
  something is opened (backboardd 36 -> 382 -> 433 -> 475 -> 508). Each death follows a texture the core refused and
  the plug-in handed CoreAnimation as nil: a texture over a buffer (23x23 RG8, 47x43 A8...), pixel format 204 (ASTC 4x4,
  1242x2688: the wallpaper), 3D textures (1x1 BGRA8: colour lookup tables).
- g4o: liblapis_gallium makes 2D array / cube / 3D textures (lapis_gpu_tex_new4, lapis_gpu_tex_write3 per slice) and
  ASTC 4x4 (204, sRGB 186); the core serves them, and a texture over memory the GPU cannot take as it is -- a buffer's
  bytes, or an IOSurface panfrost will not import (rows not 64-aligned) -- is a texture of its own filled from that
  memory when a draw or blit binds it (a surface only when its seed moved).
- g4o on the phone: the home screen, no crash (one backboardd the whole boot; only one compressed texture refused), but slow, many hangs. Frames in bursts with minute-long gaps (3 -> 30 between 26 s and 92 s, 60 -> 90 between 94 s and 162 s), the gaps full of the boot's own load (CoreData indexing, bluetoothd and FileIndexerDaemon crash loops); cache syncs 1.7 ms x 4050. g4p: a buffer-backed texture uploaded again only when its bytes moved (a copy kept, memcmp: an upload into a texture the GPU may read waits for the GPU), and measurements: the display's XR conversion and its wait + flush every 150 frames, the core's uploads and skips.
- g4p on the phone: display costs a frame ~6 ms waiting for the GPU, 1.2 ms flushing, 10 ms converting XR (~17 ms: not the limit); steady ~30 frames a second (162-173 s), long stalls at boot (27-93 s, 94-162 s: SpringBoard and the boot's load, few compiles then) and 173-192 s; backboardd 36 burnt >50% CPU over 180 s and died on `Unhandled intrinsic load_local_invocation_index` (panfrost's compiler aborts). g4q: shift_ubos lowers it -- a kernel's from its local invocation id (nir_lower_compute_system_values), a graphics stage's to the subgroup lane; the core logs a pipeline's compile time when over 30 ms (and every 50th).
- **g4q on the phone: the stalls are the compiles.** No crash (one backboardd), frames ~20-30 a second between compiles -- and each new pipeline costs the window server ~1.4 s (render_new2), one 128 s (the 30 -> 161 s gap). g4r: the NIR text dump of every stage (nir_print_shader into memory, a leftover of iOS 16's debugging) only with LAPIS_NIR_DUMP; a stage over 200 ms says its phases (AIR->NIR, optimisation rounds, preparation, panfrost's CSO). Next, by what that shows: a cache of compiled pipelines (in memory, then on disk across boots).
- g4r on the phone: per CoreAnimation fragment stage AIR ~160 ms, optimisation ~200 ms (5 rounds), panfrost's CSO ~870 ms (CPUs at 2000 MHz, little and big); the 128 s one is stage VfxXh with AIR 0, opt 0, CSO 128 128 ms -- not a compile: something held gpu->lock. g4s: every gpu->lock taken through lapis_lock/lapis_unlock with the holder's name, a wait or hold over 1 s said; Mesa's shader cache on (-Dshader-cache=enabled, MESA_SHADER_CACHE_DIR=/var/tmp/lapis-mesa-shaders, panfrost's cache key from the dylib's LC_UUID on Darwin -- no ELF build-id), so a second boot skips panfrost's compile of every pipeline seen before. Boot it twice to see the cache work.
- g4s on the phone (flashed over adb): touch dead-looking -- the NVT driver got the touches (s 131, 150, 194), but
  `gpu lock: lapis_gpu_draw2 held it 132671 ms` and `116203 ms`: one draw held the GPU lock two minutes each time
  (stage_new waited the same), the screen frozen meanwhile. Compiles still ~0.9 s of CSO (the shader cache's effect
  is for a second boot). Also found: lapis-drm takes a binary wait's point 0 as 1, so the import's signal is point 1
  and the first job attached to an imported surface got point 1 too -- already reached, the CPU free to read before
  the GPU was done. g4t: the import's BO read/write points start at 1 (the first job gets 2); lapis-drm says any
  syncobj wait over a second (handles, points, flags, each one's reached point and pending count).
- g4t on the phone: the same freeze at the lock screen. No syncobj wait over a second -- yet `lapis_gpu_draw2 held it 130874 ms` again (third boot in a row, the same place, after the first frames): one draw spends two minutes inside cso_draw_vbo without waiting on the GPU. g4u: a watchdog thread in liblapis_gallium samples the lock holder's stack (thread_suspend, thread_get_state, frame-pointer walk, dladdr image + offset) at 10, 40 and 80 s of one hold; the unstripped dylib is kept in artifacts/.mesa26-g4u-unstripped for reading the offsets.
- **g4u on the phone: the stall's stack.** The watchdog's samples at 11.6 s and 41.7 s: lapis_gpu_draw2 -> panfrost_bind_fs_state -> panfrost_update_shader_variant -> bifrost_compile_shader_nir -> bi_compile_variant -> bi_register_allocate -> bi_spill_ssa -> compute_w_entry_loop_header -> bi_find_loop_blocks; at 81.8 s in bi_allocate_registers. A CoreAnimation fragment variant over the register file, spilled: find_all_dominated_predecessors ran |blocks|-1 full passes per loop header whatever happened (O(blocks^2) each). g4v: it stops at the fixpoint and walks the blocks backwards (the same set). Unstripped dylib in artifacts/.mesa26-g4v-unstripped.
- g4v on the phone: the spill phase is gone from the stack; the stall is shorter (draw2 held the lock 25.7 s, then another) and sits in bi_allocate_registers: SSA spilling to exactly 64 left the graph allocator its spill-one-node-a-round loop. g4w: a shader over the register file is SSA-spilled down to 48.
- g4w on the phone: stalls 18.6 s and 15.4 s, each a full graph allocation of ~10 s (bi_allocate_registers from its first call); frames ~20 a second between (48-83 s). The swipe reached backboardd (driver y 2736 -> 977; hakios' inject.c only prints its first 4 samples) but its main thread waited for the GPU lock (stage_new waited 18.6 s) while a draw compiled. g4x: no reduced-pressure (32 registers) attempt for a shader just SSA-spilled; a slow stage says its NIR instructions, blocks and loops.
- g4x on the phone: every CoreAnimation pipeline is the same 31 314-instruction uber shader (5 662 blocks, 180 loops); the constants do not shrink it, its branches are on its constant buffer's bytes (hakios' Adreno path specialises on them). g4y: the adapter probes each fragment function (lapis_gpu_fs_probe: NIR size, the lowest constant buffer of 1-256 bytes, the bytes its branches depend on) and never compiles an uber shader (>= 2048 NIR instructions) whole: each draw gets the program for its buffer's control bytes (lapis_gpu_render_new3 folds those loads to constants before the optimisation loop), compiled at the first draw that has them, 64 at most a pipeline. Boot-arg metal_nospec turns it off. Logs: 'lapis-metal[...]: program ... fragment N NIR instructions' and 'uber program ... specialisation N in T ms'.
- g4y on the phone (user): lock screen still stuck, colours gone, the wallpaper black, the 'charged' text over the lock, the clock fading in and out as under a light blur; touch not answered. Log: uber shaders found (45 088 NIR instructions, buffer 0 of 52 bytes, 40 control bytes), 20 specialisations of 0.04-1.1 s each (no more 15 s stalls), but each spends ~0.56 s in air_to_nir of the whole AIR ('AIR 559ms opt 86ms CSO 2ms'), on the render thread; the swipe reached the driver and hakios input and new pipelines were made (the unlock starting), each new one a stall. The display's middle sample is opaque black every frame (310 of 13 104 samples not black). g4z: liblapis_gallium keeps the probe's NIR of an uber shader (up to 8) and its specialisations clone it instead of translating again.
- g4z on the phone (user): still stuck, touch unanswered. Log: specialisations now 60-350 ms (AIR 120-180 ms left: the vertex stage and the clone), frames go on at ~30 a second and the swipe reached hakios input, but only ~300 of 13 104 display samples are not black: g4n-g4x drew the wallpaper (middle 0xff632e), g4y/g4z leave it black. So the specialised draws are wrong, not stuck. g4za: the first 6 specialisations' final NIR, bytes and fold mask, into the log.
- g4za on the phone (user): unlocked to the home screen this time, then the home screen stopped answering touch (the screen off and on showed the same frame). Log: the wallpaper drawn (the black middle of g4y/g4z was the lock screen's own), specialisations 60-300 ms, no GPU lock waits; between ticks 55 and 75 no frame at all while the touch controller emitted (114 -> 157): backboardd idle, so nothing new was committed -- SpringBoard not answering. g4zb: g4za + ustacks=SpringBoard (main thread every 15 s from 90 s).
- g4zb on the phone (user): stuck on the lock screen this time. SpringBoard's main thread idle in its run loop every 15 s (not hung); touches reached the driver (341 emits) and hakios input with the same detection-mode sequence as k38/g4n where touch worked. The specialised NIR is right (A3Xghfc for these bytes: 14 instructions, colour in, fbfetch out). The swipe came while specialisations compiled and the NIR dumps (6 000 log lines, glass_background_sdf_cr_lph 182 kB) slowed frames to ~1 a second for ~25 s. g4zc: no dumps (LAPIS_SPEC_DUMP only); after the fold, constant folding + dead_cf + dce first so the costly loop sees the small shader.
- g4zc on the phone (user): home screen, swipes left/right work; pulling down Control Center hangs it there, and the screen off/on (LAPIS KEYS power, detection 0x1fe/0x101) still shows Control Center. Log: the display goes on at ~30 frames a second (2 100 conversions), specialisations 100-350 ms, nothing refused, no GPU waits: SpringBoard stops answering once Control Center is open (no lock screen after the power button). g4zd: g4zc + SpringBoard's main thread every 10 s from 60 s.
- g4zd on the phone (user): stuck on the lock screen. SpringBoard idle in its run loop at every sample; the touch reached hakios input (as in every boot); the lock screen did not move at all (332 samples not black throughout). The lock-screen swipe worked on g4za and g4zc and not on g4zb and g4zd, same touch path. g4ze: every backboardd thread sampled at 100, 130, 160, 190, 220 s.
- g4ze on the phone (user): home screen, one swipe right, then frozen as always. backboardd sampled at 111-231 s: main, render-server, display and hakios input threads idle (waiting for messages) from 141 s on; one dispatch worker stuck from 111 s in BKButtonHapticsController's block, dispatch_group_wait(FOREVER) (the 'clickStatesPending' / 'clickStatesConfigured' path; haptics are off on this port). No GPU wait anywhere. No GPU test program starts by itself (rc.jobs: var_store, tbprobe, net_test, ps). g4zf: g4ze without metal=1 (CoreAnimation's CPU renderer), to tell whether the touch freezes come with the GPU at all.
- g4zf (metal off, same image) on the phone (user): touch fine all along -- lock screen, pages left/right, Control Center; SpringBoard (in fact backboardd: 'userabort: backboardd aborts', a new backboardd at 171 s) still restarts on opening Settings as before. So the touch freezes come with metal=1. backboardd with the GPU, at the freeze: every thread idle (main, render-server, display, frameinfo, hakios input, our queue thread), no command buffer pending; the BKButtonHapticsController wait is there with the CPU renderer too (not it). g4zg: metal=1 + every SpringBoard thread sampled at 110, 150, 190, 230 s.
- g4zg on the phone (user): froze on opening Control Center. SpringBoard at 121-241 s: main thread idle in its run loop; 'com.apple.UIKit.inProcessAnimationManager' waiting (AnimationKit, a semaphore) at every sample -- the in-process animations wait for the next display tick; a CarKit sync XPC to carkitd waits too (likely also with the CPU renderer). Guess: the refreshes told to the window server stop with metal=1 and a transition never ends, so SpringBoard ignores touches. g4zh: new kernel -- apply.py 18 puts touch_lat=1's tl: lines (swaps, vsync on/off, each refresh, touches) into the sweetlog; band 4 drawn only when it changes (it showed over iOS every 2 s).
- g4zh on the phone (user's own finding: with the charger in, the lock screen's charging view never lets go; without it, it unlocks). tl: lines: touches reach the window server within 0.2 ms (posted -> sent), vsync never stops. The lock screen with the charger draws continuously (25-47 frames a second, GPU ~3.6 ms a command buffer). At the swipe the unlock starts and frames fall to 1 a second for 5 s: command buffers take up to 1.3 s to record (new pipelines: probes 200-450 ms, specialisations, compiles) and the GPU 50-440 ms each (3.6 ms before). The GPU clock was never set: GPUEB keeps the OPP it has after power-on. g4zi: lapis_gpu.c sends gpufreq's DVFS commit (IPI CMD 8, W2 1, W4 OPP) after the power-on, boot-arg lapisgpu_opp (default 12; 99 leaves it).
- g4zi on the phone (user): with the charger the lock screen never lets go; without it, home screen then stuck. GPUEB answered the DVFS commit (reply echoes the message: applied or not unknown); the steady lock screen's command buffers 3.2 ms (3.6 before). At the first touches command buffers held the GPU 1-1.7 s: every one committed 65.4-66.0 s completed together at 67.13 s -- one job held the GPU ~1.7 s, the rest queued. g4zj: a command buffer over 300 ms from commit to done says its draws (lapis_gpu_render_describe: entry points and NIR sizes, target, vertices, scissor, uber or not), the first 16.
- g4zj on the phone: the slow command buffers are light draws (4-94 NIR instructions each) queued behind one another: stalls of 0.3-1.3 s at 66, 73 and 102-103 s, in command buffers of 11-37 draws, most full-screen 1242x2688 into format 552 (8 bytes a pixel, '&w4a'), some into 3 attachments at once with framebuffer fetch (A3...hfcx: ~27 MB an attachment read and written per pass), plus blur downsamples. So the GPU is memory-bound on the 8-byte XR surfaces (and perhaps DRAM at a low OPP: nothing here votes for it). hakios' plug-in never handles 552 (its window server drew 4-byte BGRA); ours draws XR although supportsExtendedXR10Formats says NO -- the choice comes from elsewhere (likely the iPhone12,5 P3 / extended-colour profile). Next: make CoreAnimation draw 4-byte BGRA (half the traffic, no 11 ms XR conversion per frame), then the first-use pipeline stalls (probes 200-450 ms).
- g4zk: the cause of the XR surfaces: lapis27_mkadt.py copied the iPhone's /product artwork-display-gamut 'P3', so Darwin takes the screen for an extended-colour one (MobileGestalt HasExtendedColorDisplay) and with metal=1 the window server draws BGRA10_XR. hakios' loader writes 'sRGB' there (devicetree.c dt_identity, unless gamut=p3). mkadt now writes 'sRGB' (--p3 keeps the iPhone's). Same kernel, Mesa and plug-in as g4zj.
- g4zk on the phone (user): stuck on the Apple logo. Log: the window server's surfaces are BGRA now ('BGRA' 1242x2688, format 80), 12 450 swapped and shown, no XR conversion (frames ~10 ms in the display, not 20), SpringBoard alive, 60 specialisations made -- yet the panel shows the logo. g4zl: apply.py 19 samples a BGRA layer's pixels every 30th frame (not black, opaque, three pixels); touch_lat off.
- g4zl on the phone (user): still the Apple logo. Every sampled frame (surface 1, every 30th) is the logo: 116 of 13 104 samples lit, white middle, all opaque -- backboardd's boot screen never gave way, SpringBoard alive, CollectionsPoster launched 5 times (2 in g4zj). g4zm: g4zl without metal=1 (sRGB with the CPU renderer), to tell whether the gamut alone stops the boot.
- g4zm (sRGB, metal off) on the phone (user): boots fine to the home screen, no hangs. So sRGB alone is fine; sRGB with the GPU (BGRA frames) stays on the logo although the GPU draws ~22 draws a frame (a whole UI, not a logo) and nothing is refused. The sampler took every 30th frame: with three surfaces in turn always the same one. g4zn: 3 frames in a row every 30 (each surface), metal=1.
- g4zn on the phone: every surface of the turn (1, 3, 126) holds the logo (116 lit, all opaque) through 600 frames: the GPU draws the boot screen right and it never goes; posters as in g4zj/g4zm. g4zo: g4zn + every SpringBoard thread at 90, 130, 170 s.
- g4zo on the phone: SpringBoard at the logo (101-181 s): main thread idle in its run loop; com.apple.UIKit.inProcessAnimationManager waiting (AnimationKit semaphore) as in g4zg's Control Center freeze; a CarKit sync XPC. So with sRGB+GPU the boot-to-lock-screen transition never ends, as Control Center's did with P3+GPU: the in-process animations get no display tick. The display link is served by the window server (SpringBoard opens IOMFB only late); with the CPU renderer it ticks. Next: find what stops the window server's display-link ticks with metal=1 (P3 boots, so study it there).
- Back to P3 by default (user's choice): mkadt writes the iPhone's P3 again, --srgb for the test. g4zk (sRGB, touch_lat) re-read: SpringBoard's run loop turned ~32 times a second the whole time (a 30 Hz display link: the lock screen's charging view) and the window server drew ~45 frames a second of ~22 draws -- the lock screen was being drawn, under the boot overlay that never went. g4zh (P3, charger): at the swipe SpringBoard turned ~300 times a second for 3 s, the window server drew nothing for 4 s (records of 0.4-1.3 s), then ~10 frames a second GPU-bound.
- g4zo without the charger (user): the same logo; the window server drew ~21 draws a frame for 3 600 command buffers, every surface the logo. So the charger is not it: sRGB + metal=1 keeps the boot overlay up. Staying on P3. What is left on P3 for the freezes: (1) the render thread's first-use costs -- a new uber pipeline's probe (air_to_nir of 45 000 instructions, 200-450 ms), each specialisation (100-350 ms), ordinary compiles (5-80 ms), up to 1.3 s in one frame at a transition; (2) the GPU at ~100 ms a frame in blur-heavy transitions (8-byte XR, three attachments, framebuffer fetch).
- g4zp (P3, touch_lat): the adapter compiles specialisations on two worker threads; a draw whose specialisation is not made yet is left out of its frame (the pass's Clear kept) instead of the frame waiting 0.1-0.35 s for it; past 64 contents a draw is left out rather than the uber shader compiled whole. The probe is kept per fragment function (AIR hash), so only the first pipeline of a function pays it (200-450 ms), not each new set of constants.
- g4zp on the phone (user): stuck on the lock screen, touch unanswered. Log: the probe once per AIR works (93 KB AIR, 600-780 ms the first time, 0.1-0.4 ms after); but specialisations on the workers took 0.4-5.4 s each (contending with the render thread for the CPU and the GPU lock), 39 draws left out meanwhile; frames still recorded in up to 0.5-1.3 s (ordinary pipelines still compiled on the render thread), the GPU up to 1.0-1.5 s a command buffer at 65-80 s and 0.5-0.6 s at 135-140 s. Touches arrive (37-84 per 5 s) and SpringBoard turns, the lock screen does not open. With metal=0 the same system is smooth (g4zf, g4zm). G4 is not usable yet: the GPU path needs the memory bandwidth (XR) and first-use compile costs solved together.
- g4zp re-read: lapis-drm's submission count against command buffers: mostly one submission each, but in bursts one command buffer made 120-160 submissions (calls 14000-14500: +122 and +162 submissions for 5 and 1 command buffers) -- each a whole pass of the 8-byte screen (and its attachments) loaded and stored, plus sync_all_maps() (100+ maps, 40-125 MB, ~1.5-2 ms) before each. g4zq: lapis-drm counts submissions (lapis_drm_submits, Mesa lapis_gpu_submits); the adapter says, for the first 24 command buffers whose pieces flushed, which pieces did and how many times (with whether a draw samples its own target).
- g4zq on the phone: stuck on the lock screen at once. Pieces that set off submissions: every switch to a target sampled next (the blur downsamples, glass_background_cr, icons/paths into small targets) -- 2-12 a command buffer, Metal-normal; each one a whole pass of every attachment loaded and stored (full screen 8-byte XR, some passes three attachments) and a 2.2 ms sync of 356 maps (74 MB). CoreAnimation stores its mask attachment DontCare and loads some DontCare; the adapter loaded and stored all. g4zr: a pass's first draw clears what it loads DontCare (free on the Mali), and what a pass stores DontCare is invalidated (panfrost leaves it out of the write-back: lapis_gpu_discard); boot-arg metal_keep_all=1 for the old way.
- g4zr on the phone (user): still stuck on the lock screen; during touches the GPU's command buffers 200-390 ms median (max 1.5-1.9 s), specialisations up to 1.7 s on the workers. Is the GPU at the clock it is asked? g4zs: lapis_gpu.c measures the GPU's clock from its cycle counter (GPU_COMMAND 0x103, GPU_CYCLE_COUNT 0x90) against the kernel's time: before and after the DVFS commit and at each idle check; boot-arg lapisgpu_opp=0 (1.3 GHz) for this one.
- g4zs: the GPU runs at ~265 MHz (cycle counter at 1-60 s; 4 MHz before its cores are up), and GPUEB's commit to OPP 0 (1.3 GHz) changed nothing. mtk_gpufreq_wrapper.ko: gpufreq_commit sends [magic, 8, TARGET, 0, OPP] (TARGET 1 GPU / 2 stack on a dual part), gpufreq_dual_commit [magic, 9, 0, 0, GPU OPP, STACK OPP], gpufreq_fix_target_oppidx [magic, 13, TARGET, 0, OPP]. g4zt: once the GPU is up (at its 1 s check) each is tried in turn -- commit GPU, commit stack, dual commit, fix GPU, fix stack -- with the clock measured after each (lapisgpu_opp=0).
- g4zt on the phone: **the GPU clock is fixed** -- gpufreq's commit (IPI cmd 8, target 1, OPP 0) sent once the GPU is up (its 1 s check) takes it from 264 MHz to 1299 MHz (cycle counter); g4zi-g4zs sent it during the power-on, before the GPU ran, and it did nothing. At 1.3 GHz the steady lock screen still costs the GPU 37-65 ms a command buffer (p90 50-90 ms, ~10 frames a second) and the unlock 0.5-1.6 s spikes: the work is memory-bound, not clock-bound.

## G4 paused (2026-12-01, the user's call): back to the CPU renderer, the other drivers first, the GPU last

Where it stands: metal=1 draws the lock screen and home screen through the Mali (P3 gamut, 8-byte BGRA10_XR frames converted for the panel), but transitions (unlock, Control Center) stall for seconds and SpringBoard's in-process animations never finish. metal=0 (CoreAnimation's CPU renderer) is smooth (g4zf, g4zm) and is the daily image again.

What is done and kept (all in git):
- uber-shader specialisation (lapis_gpu_fs_probe, lapis_gpu_render_new3; the probe kept per AIR; the probe's NIR kept for specialisations), compiled on two worker threads with draws left out meanwhile;
- Metal DontCare loads cleared / DontCare stores left out of the write-back (metal_keep_all=1 for the old way);
- diagnostics: slow command buffers' draws, submissions per piece (lapis_drm_submits), the GPU clock from its cycle counter, touch_lat lines into the sweetlog (apply.py 18), BGRA layer sampling (apply.py 19);
- the GPU clock set through GPUEB after power-up (lapisgpu_opp, default 12 -- g4zt ran 0 = 1.3 GHz).

Plan when the GPU is taken up again, in order:
1. Clock: keep only gpufreq commit (cmd 8, target 1) after the GPU is up; pick the OPP by load (a simple governor, or 12 fixed) -- OPP 0 always is hot. Drop the five-way try.
2. Memory traffic, the real limit at 1.3 GHz: (a) why sRGB + metal=1 keeps backboardd's boot overlay up for ever (sRGB halves every pass and removes the 11 ms XR conversion: g4zk-g4zo, the GPU drew the lock screen under the logo; CPU + sRGB is fine) -- look at the overlay's dismissal animation (backboardd's in-process animation and its display-link ticks); (b) whether DRAM's frequency needs a vote (GPUEB / DVFSRC) like Android's GED; (c) fewer whole-screen passes: a frame splits into 2-12 submissions where CoreAnimation samples what it drew (blur, glass) -- each loads and stores the full-screen attachments.
3. CPU-side cost per submission: sync_all_maps cleans every mapping (350 maps, 74 MB, ~2.2 ms) before each submission -- clean only what the CPU wrote (Mesa's pools, the plug-in's buffers), not textures uploaded once.
4. First-use costs: ordinary pipelines still compile on the render thread (5-80 ms); a specialisation takes 0.1-5 s on the workers (each translates the 93 KB AIR again for new constants: translate once per AIR with function constants as loads, then fold).
5. Display ticks: SpringBoard's UIKit inProcessAnimationManager waits for a tick during the stalls; re-check once 2-4 are done before chasing it on its own.

## G4 taken up again (2026-12-09, the user's call): k205-k208

metal=1 on today's system boots and is smooth in Settings and on the home pages (k205). The freezes were memory
address space, not the GPU: ramfs's pages fragmented the kernel's shared data range and LapisGPU could not get its
full-screen buffers; k207 empties /private/var/dirs_cleaner at boot and moves ramfs to the private range first.
What is left is first-use cost: uber-shader specialisations (0.1-2.8 s) leave draws out (icons flicker) for the
first minute; k208 keeps finished NIR on disk across boots (lapis_target.c spec_load/spec_save). Details and next
steps: device/lapis_ios27_k195_k208.md.

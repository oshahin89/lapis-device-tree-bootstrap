# Lapis iOS 27: camera quality and the GPU again (k195-k208, 2026-12-08/09)

Where things stand at k208, and how each piece is built. The phone flashes `kNNa.img.gz` with `kNN_flash.sh` and
goes back to stock boot_a with `kNN_after.sh`; images are built as in device/lapis_ios27_plan.md (mkpayload.py +
`LAPIS_NO_GPUFW=1 tools/lapis_dual_image.sh`, the ADT carries the GPU firmware itself).

## Camera (lapiscam=6)

- k195: /dev/hakios-camera (hakios's RWFRAME1, RAW10 GBRG) made at init; `/arm-io/isp camera-rear=1` in the ADT
  (tools/lapis27_adt_camera.py) so MobileGestalt shows Camera.app.
- k196-k198: libhakios-nodepth (device/xnu27-userland/nodepth.c, injected into cameracaptured + Camera) hides depth
  and drops the video-thumbnail, movie, depth and vision sinks CMCapture could not connect ("Output can't be nil").
  Photos are taken and saved.
- k201/k202: the whole sensor (4080x3060) is written by CAMSV and binned 2x2 to 2040x1530 in the kernel
  (lapis_camera.c cam_to_raw10); read through a second, cacheable mapping flushed before each frame: ~28 ms a frame
  (the write-combining mapping took ~130 ms and the shutter never fired).
- k203: focus. The VCM at I2C8 0x0c (Android's main_vcm): AFVDD = MT6369 (SPMI 5) VIBR, enable 0x1bc1 bit 0, voltage
  0x1d99 low nibble, index 9 = 2.8 V (from vendor_boot's mt6369-regulator.ko); init 02=02 06=40 07=7c 02=00 10=01;
  position 03 = high, 04 = low (10 bits). OTP: infinity 310, macro 702. The header's focus is the position, so
  hakios's contrast autofocus runs and its FOCUS commands move the lens. User: works, photos clearer.
- Still open: the preview stays black (CPU and GPU renderer alike). The camapp size fix runs (0x0 -> 414x896);
  Camera.app gets the 1656x1242 surfaces, backboardd never looks the 1654x1240 preview surfaces up (k204's
  MiniIOSurface lines). Colour tuning (no /hakios/fw/camera-s5khpe.isp) and video recording are not done.
- k200 (preview scalers BGRA only) crashed cameracaptured ("output pixel format () doesn't match the pixelBufferPool's
  pixel format (BGRA)"): reverted; device/xnu27-userland/capture_preview_bgra.patch keeps the experiment.

## GPU (metal=1) again

- k205: `lapisgpu=1 metal=1 lapisgpu_opp=0` on the k204 kernel and root: boots, Settings and the home pages smooth
  for minutes; after the camera the screen froze.
- k205/k206: not free memory but the kernel's DATA_SHARED address range: ramfs (/private/var, 1.7 GB) took its
  single pages there first and the GPU's 3-35 MB buffers found no room ("no buffer of 27525120 bytes" with 100 MB
  free; waiting never helped). 819 MB of it was /private/var/dirs_cleaner: each boot's temporary folders, never
  deleted, saved and loaded again by var_store.
- k207: bin/lapis_rmdirs (device/xnu27-userland/rmdirs.c) empties dirs_cleaner first thing in etc/rc.jobs
  (1776 -> 961 MB); ramfs takes pages from the private range first (device/xnu27-patches/lapis_memory_k208.patch,
  apply.py 23). No GPU buffer failed after that. Icons flickered for the first minute: draws left out while their
  uber-shader specialisations compiled (0.1-2.8 s each).
- k208: Mesa keeps each stage's finished NIR on disk (lapis_target.c stage_new, spec_load/spec_save, BLAKE3 key)
  under /private/var/mobile/Library/LapisShaders, which var_store keeps, and Mesa's own cache moved there from
  /var/tmp. The first boot fills it (stay 5+ minutes for var_store's save); later boots should start smooth.
  Log: "shader cache: N read from disk, M made". LAPIS_SPEC_NOCACHE turns it off. Untested.
- k208 second boot: 536 shaders read from disk, 64 made; at unlock 15-37 ms a specialisation (k207: 0.2-2.8 s).
  The freeze that boot was the camera: Camera.app (opened from the lock screen) went to Video's 1920x1080 format
  and cameracaptured aborted on each relaunch ("output pixel format () doesn't match the pixelBufferPool's pixel
  format (420f)"), after which SpringBoard stopped answering.
- k209: nodepth.c makes -[CAMCaptureCapabilities isSupportedMode:withDevice:] refuse every mode but Photo.
  Built (artifacts/.xnu27-k209), not pushed yet (phone was not on USB).
- One non-fatal GPU fault each boot: `CSG1 CS0 ... fault 0x858` (DATA_INVALID); not chased yet.

## Where the pieces live

- Kernel: ~/xnu27-local (apply.py's tree); lapis_camera.c and LapisGPU.cpp are copied from lapis_touch/;
  ramfs/loader_return/MiniIOSurface by lapis_memory_k208.patch. Build: ~/ios27/scripts/bk.sh.
- Root (small image) tree: ~/ios27/root26-darwin-tree, image by reference/hakios-xnu-kernel/tools/apfs/mkapfs.py.
  Not in git: libhakios-capture (hakios source, rebuilt by ~/ios27/scripts/bcap.sh only for k200), nodepth
  (bnd.sh), btlog (bb.sh), lapis_rmdirs (brm.sh), liblapis_gallium (tools/mesa/build-mesa26-linux.sh MESA_KEEP=1 +
  lapis27_mesa_adapt.sh), etc/inject.conf (nodepth: cameracaptured Camera; btlog also in Camera), etc/rc.jobs.
- Artifacts: artifacts/.xnu27-kNNN (kernel.macho, ADT, cmdline, images, scripts).

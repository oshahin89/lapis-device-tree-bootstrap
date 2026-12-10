# Lapis iOS frame path, mapped against the k222 freeze

## Render side

1. The app's Core Animation content and system transition layers are inputs
   to the window-server composition. The captures show the Settings
   process, SpringBoard appearance transitions and IOSurface import by
   backboardd, but do not attribute the imported surface to a specific scene.
2. HakiosMetal imports shared textures with
   `hakios_metal_texture_new_iosurface`. A direct import uses shared GPU
   storage. The fallback creates a private texture and
   `texture_refresh` copies the source on a changed IOSurface seed.
   That fallback short-circuit applies to sampled sources too; the k222
   target flags alone cannot tell whether a sampled source was a fallback.
3. The Metal bridge selects a program, takes texture references, and fills
   the draw arguments. During command-buffer execution, `run_draw` and
   Gallium's `lapis_gpu_draw2` set the render target and bind shader
   resources (including fragment textures) before Gallium/Panfrost submits
   jobs to the Mali. The output for the measured display layer is a pair of
   rotating extended-range surfaces, distinct from the app-sized BGRA input.
   Flush and fence completion show work retired, not that it sampled the
   desired texture or wrote new visible pixels.

## Present side

4. `IOMobileFramebuffer::swapEnd` queues the surface references. Its
   presenter thread calls `show`, which checks `MiniIOSurfaceDrawn`.
   The Lapis backend waits on outstanding submissions for active
   nonfatal groups up to a budget and synchronizes the CPU-visible
   surface cache. A timed-out frame can be dropped, leaving the previous
   panel contents in place.
5. In `show`, `lapisXRLayer` converts the extended-range layer to
   BGRA. `drawLayer` handles geometry/scaling and blending where needed,
   and `copyBackBuffer` copies to the mapped panel framebuffer when
   staging is enabled. This is distinct from Metal composition. The
   original-layer fingerprint is measured before color conversion, with
   separate converted-layer and framebuffer fingerprints downstream.

## Differential and next measurement

In both k222 Settings failures, the upstream original-layer samples
stopped changing while presents and successful batches continued. No
capped panel-drop warning was emitted in the three compared captures;
the continued k222 completed presents are the stronger evidence.
Neither a stalled panel alone nor a bad XR-to-BGRA conversion alone
explains those identical earlier samples. A CPU visibility problem
before the sampling point remains possible.

There is a specific blind spot in the Metal bridge: when a shader variant
is not ready (or reaches the variant limit), the draw can be replaced by
the pass's clear path before an OP_DRAW is recorded. The batch can still
complete successfully. The specialization lines show draws were left
out near Settings entry in both failed k222 boots and in the k223 boot
that displayed Settings successfully. Those cumulative totals are not
per surface and do not identify the missing frame's draw.

The narrow next check is metadata for the relevant final-pass draw:
source IOSurface ID / known generation or refresh outcome, actual
fragment binding, and draw-vs-clear-vs-omitted plus target/store action.
Pair it with the existing original-layer fingerprint, without extra
GPU readback. If the fresh source never gets bound, inspect the scene
handoff; if it is bound and the target still reads stale, inspect
draw/store/visibility instead. Do not treat absence of a source ID as
proof of no draw: an intermediate texture can have no IOSurface ID.

Code checked: exact k222 instrumented Metal source, the generated
k223 MiniIOMobileFramebuffer source (additional tile probe), local
BoardGPU / lapis_gpu backend, and the tracked Mesa 26 bridge patch.
The closed-system Core Animation handoff is inferred from the observed
process/import boundaries, not from Apple source. No rebuild or flash.

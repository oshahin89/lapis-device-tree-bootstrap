# k227: compare incomplete artwork and early freeze on the CPU renderer

The operator reports recurring incomplete rendering across several elements,
not only the battery icon (number present, outline and fill absent). It
was visible on previous builds, so treat k226's immediate Home hang as a
separate observation unless this control links them.

Control: k226 P3 baseline, made with the identical kernel, ADT, startup
payloads and root APFS. Change only metal=1 to metal=0. Verified source
image SHA, reproduced k226 payload, verified exactly one differing byte in
the inner payload, and checked roundtrip packing, stock Android tail,
vbmeta, trailer and the 64 MiB total. No binaries or raw logs in Git.

When authorized, boot once and assess two outcomes separately:
1. At first visible Home, check whether the battery outline/fill and other
   known missing shapes are present; record which ones. Use an external
   photo of the affected crop only if convenient.
2. Once Home has visibly updated, try a few swipes and one Settings entry
   as a separate motion/transition check. Capture the full ring on return
   to Android and confirm the actual render path before interpreting results.

If artwork returns, prioritize the Metal route (not a proven individual
mask, texture or shader defect). If it remains missing, inspect the common
UI/compositing path and art inputs; this does not rule out GPU involvement
in the hang. If Home isn't reached, the visual control is inconclusive.
No handset action performed during preparation.

Verified image SHA-256:

`3f873dd401304891e3b4a3ae2eceba50c3de50cb195d52873505009655123d7b`

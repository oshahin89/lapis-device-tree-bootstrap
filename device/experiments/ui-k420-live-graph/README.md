# K420: discriminate GPU contents from CPU alias and inspect one live input

K419 matched presenter swap 184 to successful group 1 seq 279, with
unchanged samples before and after scoped cache maintenance, before
conversion. That cannot separate real GPU output from a stale mirror
shared by the two CPU views. The isolated reuse regression makes this a
real distinction. K419 captured metadata but no actual live intermediate
pixels. A targeted live test is warranted before changing the renderer.

K420 retains K419's kernel/presenter witnesses and standalone regression.
Inside the existing passive backboardd trace, after its real fence, only
for the current submit generation, GPU-copy nine 4x4 tiles to a fresh
scratch texture. Hash the same packed tile order in the public CPU alias
before the extra GPU work. Also sample the largest non-alias fragment
input offered by an actual final XR draw, recording consumer operation,
binding, prior producer operation and its mip if present. The latter is a
candidate not proof of hardware shader consumption, and post-fence contents
may include later writes in the same command buffer. No valid input means
inconclusive. One attempt per phase around 117 s; no copying out of the
105–145 s trace interval. Stop validity claims if an eligible CB raced,
the copy fence failed, or there was no actual new submission. A CPU/GPU
mismatch points to visibility or copying; exact agreement on repeated
tiles points to stagnant output before presentation. Compare both against
actual user gesture timing. Restricted diagnostic GPU copies are temporary;
no extra synchronization has been added as a permanent renderer fix.

Build gates verified on the host: same passive flag used successfully in
K419 at 108.2 and 119.3 s; corresponding display format is supported by the
same linked Gallium library. Required capture strings and GPU copy/read
exports verified; tested packed tile ordering with padded XR rows and one
intentional mismatch. Binary/link/signing and boot-image round-trip passed.
Reconstructed K419 exactly and verified only the signed plugin changed in
the second ramdisk (96 paths), preserving cmdline, kernel, ADT, Android
tail, CPU fallback and modem configuration. Not a hardware fix yet.

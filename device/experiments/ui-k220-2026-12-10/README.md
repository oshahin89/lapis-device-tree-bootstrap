# k220: investigate transition freeze without Spotlight

k219 recorded continuing touch delivery and swaps with unchanged sampled
framebuffer content after sleep/wake. The operator confirms freezes also
occur outside search. Treat Spotlight's model-loading abort as a separate
reproduction and do not change its resources for the first k220 test.

## A: display observation only

`input-fingerprint.patch` layers on the k219 fingerprint patch. It samples
the packed source of layer 0 **after** XR10 conversion, under the same
read lifetime and bounds check as the compositor, and places the hash
and the converted surface ID on the same swap record as the CPU-visible
framebuffer hash. Zero means unavailable. On direct framebuffer mode
`src` (the separate backbuffer) remains unavailable. No raw pixels are
added to the new markers. The render path/boot arguments and the
on-device system partition are not changed by this build.

Keep brightness steady. Unlock and swipe Home pages, open Settings,
open a submenu, then go back to Home without ever opening search.
If frozen, make a distinct swipe, power off/on once, and swipe again
before returning to Android. Record which screen was last visible.
Review the entire unwrapped ring; align input, swap completion, and
both hashes. Compare each hash to its earlier values, not to the other
hash (the source and display have different geometry). Both flat with
ongoing touch/swaps points up toward the incoming content; input moving
while framebuffer stays flat points between source and composition; both
moving while the visible panel stays frozen pushes investigation beyond
the CPU-visible framebuffer. Sparse samples and layer-0-only coverage
limit all three inferences.

The k219 payload was reproduced before substitution. Host pack/unpack
verified the k220 payload, identical Android tail, ramdisks, boot
arguments, Android header apart from kernel size, trailer and vbmeta.
Not flashed or hardware-tested.

## B: separate Spotlight resource experiment

The connected phone's iOS system partition matched the local k148 APFS
at five spaced 1-MiB ranges (including the header). The APFS directory
has model metadata but neither of the two compiled L3 model directories.
The extracted original system has both and it matches build 24B156.
The two directory trees are staged together in a local archive that
round-trips byte-for-byte per file. Nothing from the archive is applied
to the phone. Test later with the same display baseline, with only those
resources changed; verify asset resolution and look for the model-loading
abort again while typing. Do not interpret a successful search test as a
fix for freezing elsewhere.

Local k220 image SHA-256: b367ceffd49a5af177f0ce0f3f3a0a933cdb3306ee3bf56b868639b71fee38af

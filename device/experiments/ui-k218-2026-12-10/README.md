# Lapis k218: time-bound SpringBoard startup sampling

Prepare-only, not flashed. Collect up to five 32-frame thread snapshots
at 8, 15, 22, 30 and 38 missed startup checks, plus one recovery snapshot.
Record monotonic timestamps so the Launch Services reseed worker can be
identified and its wait bracketed against the main queue. This samples
stacks; it does not hook exact database entry/exit or prove lock ownership.
The backboardd snapshot depth and rendering path are unchanged.

Apply startup-samples.patch with git apply --unidiff-zero to the
k217 working source (SHA-256: 0725bebf8bd8b5a5e8ca8c7c750aee843d9c4a49ab31a954c7c0188bee1d941d). The patch
is based on the k217 local diagnostic source, not the k211 Git version.

The diagnostic dylib compiled, was PAC-stripped and ad-hoc signed using
the k217 toolchain. All 66 files were read back from the regenerated APFS
image and matched the staged tree. Only hangdump differs in the staged
tree. The new 64 MiB image was round-trip verified: same command line,
Android trailer and vbmeta; same decompressed bytes outside the APFS
ramdisk. k218a.img SHA-256: 87050123101571e9014e5a3ca605e3f88b321cabab573a48183cc99501f2d341.

On hardware, confirm the known boot image and rollback before installing.
Compare the reseed wait frames and first recovery timestamp in one boot.

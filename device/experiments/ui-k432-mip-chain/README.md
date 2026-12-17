# K432 exact-mip transfers and blur-chain regression

See the [K431 unplugged result](K431-result.md). The live observer
previously read only mip zero. The public two-dimensional transfer
entry points also refused CPU access to every nonzero mip.
K432 routes reads through the requested Gallium level, validates
minified bounds, and copies the format's rows or compressed block
rows. The original level-zero ABI remains as a wrapper. Existing
Gallium subdata support provides writes at nonzero levels. It does
not alter rendering formats, discards, global cache policy or
permanent GPU waits.

The bounded startup probe records the **producer's written mip** for
selected intermediate textures and fingerprints it before the next
selected consumer. That label does not assert the consumer sampled
that mip. The transfer can force a batch boundary, so the live trace
is a diagnostic perturbation. A changed visual outcome on this
image alone cannot establish a compositor fix.

The isolated hardware regression calibrates nonzero and zero
RGBA16Float mip read/write, draws from mips 0 to 1 to 2, then samples
mip 2 into a fresh texture. It verifies exact half-float words at
each stage and preserves mip 0. All four combinations of shared vs
distinct texture storage and single vs split command buffers run.
The AIR translator emits explicit `txf` LOD 1 and LOD 2 in the
new consumer shaders. This is a controlled analogue of the K431
blur chain, with known expected inputs and outputs.

- If distinct textures pass and same-resource draws fail, isolate
  Panfrost's resource hazard handling and the read/write mip range.
- If mip writes match but subsequent explicit LOD reads fail, inspect
  the sampler descriptor, LOD lowering and resource visibility.
- If all cases pass, compare selected live producers and consumers
  against the calibrated behavior before changing blend, shader or
  synchronization policy.

```sh
D=device/experiments/ui-k432-mip-chain
O=$(mktemp -d "$PWD/artifacts/.gpu-k432-mip-build.XXXXXX")
bash "$D/build.sh" "$O"
python3 "$D/test-mip-transfer.py" "$O/gallium/lapis_target.c"
PYTHONDONTWRITEBYTECODE=1 python3 "$D/package.py" "$O"
(cd "$O" && sha256sum -c SHA256SUMS)
```

The host transfer regression verified level selection, bounds,
compressed block rows, row padding and the prior level-zero entry.
The native AIR translator checks, isolated child supervisor, blend
range, cache key, IOSurface lock, coverage binding, pass boundary,
late input, and bounded shader wait regressions passed. The baseline
K429 Gallium re-linked byte for byte. K432 adds the mip reader export;
the build ID mechanism retains the earlier caches in their original
namespaces and isolates the new library. The boot package verifies the
K431 kernel, ADT configuration, boot args and Android tail.

Use an unplugged boot first with Safari closed, then try touch, unlock
and ordinary transitions only if the screen remains responsive.
Let the isolated tests run for at least three minutes before returning
to Android. Collect the SWEETLOG and restore and verify stock after
each run. Further charging comparisons can use the same image after
the basic rendering boundary is established.

Verified 64 MiB boot image SHA-256:
`5db60df1c5224466a02245e9e11128664ad161e62626092676b0940785a5b4c4`.
K432's device pixel results and effect on the freeze remain pending.

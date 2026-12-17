# K433 exact-LOD and nonintrusive startup control

See the [K432 hardware results](K432-result.md) and the
[K431 comparison](../ui-k432-mip-chain/K431-result.md).

K433 retains the signed K432 Gallium library, exact-level CPU
transfers, K431 kernel and instrumentation windows, existing
workarounds and the same `metal_diag=1` boot arguments. It disables
K432's new pre-consumer live CPU read in that mode. The read remains
available in mode 3. Existing post-fence observations and normal
rendering paths remain in use.

The independent `--mip-fetch` child initializes three different
RGBA16Float values per pixel position on a source texture. It
samples explicit LOD 0, 1 and 2 separately into a level-zero
destination. The mip chain uses independently initialized decoys
on every mip of each texture and rotates the four lanes in each
shader pass. Fetching an earlier mip now produces different bits
even with shared texture storage. The split tests still check each
completed write. When the GPU completes but pixels mismatch, the
test continues through subsequent checkpoints and checks mip 0
preservation. The earlier Store, RT2, native copy, live draw and
live blit children still run.

Interpret the hardware results in this order:

1. If direct LOD 0 passes and direct LOD 1 or 2 returns another
   initialized level's values, investigate instruction or descriptor
   LOD selection using that single-output pass. If it returns zero
   or another unknown value, include CPU upload visibility and
   texture layout. The control writes no nonzero mip on the GPU.
2. If direct fetch passes and the chain fails after a verified
   split producer, isolate GPU attachment writeback and subsequent
   texture access to the rendered mip. Shared-only or aliased-only
   failures narrow the hazard and lifetime investigation.
3. Compare visible startup and the first stale XR tag with K432.
   The new standalone children begin after the observed K432 startup
   interval. If K433 repeats, compare with a K431 control to isolate
   the Gallium and transfer delta. Changes in timing or shader-cache
   state across separate boots remain possible.
4. If initial UI works, test repeated Home and Settings navigation,
   app transitions, idle and display sleep/wake over sustained use.
   Repeat the unplugged baseline before comparing charger-connected
   boot and charger hot-plug. Exercise Safari separately.

Build from the repository root with the existing local K431 and K432
artifacts:

```sh
D=device/experiments/ui-k433-mip-control
O=$(mktemp -d "$PWD/artifacts/.gpu-k433-mip-control.XXXXXX")
bash "$D/build.sh" "$O"
python3 "$D/test-oracle.py" "$O"
python3 device/experiments/ui-k432-mip-chain/test-mip-transfer.py "$(cat artifacts/.gpu-k432-mip-build-latest)/gallium/lapis_target.c"
python3 device/experiments/ui-k428-rt2-controls/test-supervisor.py "$O/lapis_content_test.m"
PYTHONDONTWRITEBYTECODE=1 python3 device/experiments/ui-k432-mip-chain/package.py "$O" --control
(cd "$O" && sha256sum -c SHA256SUMS)
```

The arm64e adapter and test compiled and signed. The host oracle,
exact-level transfer, supervisor and log-correlation tests passed.
The package reconstructed the K432 payload, verified unchanged
kernel, ADT, early ramdisk, boot arguments and Android tail, and
compared all 96 APFS entries. Only the adapter and standalone test
binaries differ. Boot image size is 67,108,864 bytes. The installed
image read back at SHA-256
`103b1aead9ec18bf56fcde8e8f75b9ddab35518feb92637c4afdc8a0d3e40f86`.
The verified stock backup remains available. The controlled
hardware boot and its subsequent stock restoration are pending.

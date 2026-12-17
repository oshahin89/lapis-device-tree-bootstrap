# K434 Valhall v11 integer-fetch correction

See the [K433 hardware findings](K433-result.md).

The exact-lane direct test returned the mip 0 marker for nonzero LOD
with a CPU-initialized input and a level-zero render target. Native
compilation of the same AIR shows LOD 1 and 2 survive translation
and enter Valhall's narrow image operand as `0x01000000` and
`0x02000000`. The correction sends nonzero constant `txf` LODs on
v11 through the existing staging register used by dynamic LODs.
The disassembly verifies those exact values in the third staging
operand and `TEX_FETCH.texel_offset` set. LOD 0 is byte-identical
on v11, and all three v12 fixtures are byte-identical. Dynamic
fetches, sampled-texture LOD, sampler descriptors and explicit
offset packing otherwise retain the existing implementation.

The faulty selection is confirmed by K433 hardware. K434 tests
the compact operand as the cause by changing only how it carries
the LOD. Descriptor behavior and staging effectiveness on the
device still require verification. The named live QuartzCore blur
shaders use filtered sampling. Their first incorrect input or draw
remains unresolved.

Build and verify from the repository root with the verified K432
and K433 artifacts and the existing Mesa build trees:

```sh
D=device/experiments/ui-k434-valhall-fetch
O=$(mktemp -d "$PWD/artifacts/.gpu-k434-valhall-fetch.XXXXXX")
python3 -B "$D/build.py" "$O"
python3 -B "$D/test-fetch.py" "$O"
python3 -B device/experiments/ui-k432-mip-chain/package.py "$O" --valhall-fetch
(cd "$O" && sha256sum -c SHA256SUMS)
```

The iOS relink reproduced the archived unsigned K432 library byte
for byte before replacing one compiler object. The new signed
Gallium dylib is the sole changed APFS entry. The package verified
all 96 entries, reconstructed the K433 payload, and verified the
kernel, ADT, boot arguments, early ramdisk and Android tail.
`metal_diag=1` remains active. The existing shader cache
namespace isolation remains in force. The new library may compile
shaders at different times from the warm K433 boot.

K434 boot image size is 67,108,864 bytes. SHA-256 is
`22634ebef562a80d29e7f1f1f90e3b10434862c7f147a5e7ede2b77be9b03ac2`.

On an unplugged hardware boot, capture the first visible transition
and allow all eight test children to complete. Expected direct test
first words are `3120/3220/3320`. Expected chain first words are
`3020/3040/3060` in all four configurations, with mip 0 preserved.
All 16 Store checks, RT2, R32Float, native copy, live draw and live
blit should pass. Capture the complete SWEETLOG and restore and
verify stock before further experiments.

If the direct test still returns mip 0, prioritize the sampler
handle and descriptor path against a matched runtime-LOD control.
If the integer fetch and mip chain pass but XR still freezes,
compare a calibrated filtered `txl` read using the blur's normalized
coordinates, inline sampler and uniform-supplied LOD. Correlate the
first affected draw with the GPU group and resource and measure
producer output before the compositor consumes that mip. If it
starts rendering correctly, verify sustained unlock and Home,
Settings and normal app transitions, idle, and sleep/wake. Repeat
with charger-connected boot and hot-plug, and keep Safari separate
from the primary stability check.

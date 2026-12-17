# K435: distinguish integer mip fetch from filtered mip sampling

Diagnostic only. The exact K433 kernel, ADT, boot arguments, Gallium, and Metal adapter
are retained, including K424, K425, K427 and K429 corrections. Keep GPU rendering
enabled. The only changed APFS payload entry is /bin/lapis_content_test. Do not
treat the unsuccessful K434 compiler variant as a fix.

The new isolated --lod-controls process verifies CPU-uploaded solid half-float
markers (mip 0/1/2: 3000/3400/3800) and validates all four lanes of every 16x16
output pixel. Runtime integer LOD uses an independent UBO, texture slots 0 and 1,
and compares default with a permissive [0,2] sampler. Normalized filtered paths
use a constant nearest LOD and a runtime LOD under the QuartzCore-style inline
sampler, plus a linear mip blend at 1.5 (expected 3600). The existing eight
regressions, including the GPU-produced mip chain, still run separately.

From the repository root with the local archived K432/K433/K434 staging inputs,
Theos, LLVM 21, and the existing XNU toolchain:

    o=artifacts/.gpu-k435-lod-controls-rebuild
    bash device/experiments/ui-k435-lod-controls/build.sh "$o"
    python3 -B device/experiments/ui-k435-lod-controls/test-native.py "$o"
    python3 -B device/experiments/ui-k435-lod-controls/package.py "$o"
    (cd "$o" && sha256sum -c SHA256SUMS)

Offline: built and signed the test, verified the native AIR interfaces and
disassembly (TEX_FETCH for runtime integer LOD; TEX_SINGLE explicit for
normalized filtered LOD), and compared the reconstructed APFS manifest and
boot image components against K433. This checks the diagnostic construction,
not hardware pixel outcomes. Original prepared image SHA-256:
8fdcb72280bb52d88ad7841cda6104167c94b29a899f52d8fdc901baffea6c4c.

Interpretation: if normalized nearest and linear mip sampling pass while
integer fetch fails, do not attribute the QuartzCore freeze to integer fetch
without a live-path witness. Next test normalized sampling of GPU-produced
mips with the relevant resource transitions, or pursue the first stale
compositor pass. If both paths fail, use the texture-slot/sampler results to
choose between descriptor/view plumbing and opcode lowering; do not infer a
specific fault from completion alone. The separate Store failure must remain
visible and cannot be counted as a pass.

### K435 hardware result and K436 preparation

See the [exact K435 hardware matrix and K436 success criteria](K435-result.md).
Build the paired test-only K436 candidate in a new output directory:

    o=artifacts/.gpu-k436-centered-lods-rebuild
    bash device/experiments/ui-k435-lod-controls/build.sh "$o" --center-controls
    python3 -B device/experiments/ui-k435-lod-controls/test-native.py "$o"
    python3 -B device/experiments/ui-k435-lod-controls/package.py "$o" --center-controls
    (cd "$o" && sha256sum -c SHA256SUMS)

No production change is needed to apply the centered test. Keep the corner
variants so their predicted quarter-weight result remains visible alongside
interior and calibrated center measurements.

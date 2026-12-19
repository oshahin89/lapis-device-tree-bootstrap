# K451 hardware candidates

This supersedes the implementation status in [the accepted plan](K451-plan.md). [Inventory and mobile procedures](ARTIFACTS.md). Four offline-validated diagnostic builds, no K451 hardware result. The [K450 findings](K450-results.md) remain the evidence baseline. No change to phone state.

## C and matched WARM

C retains the original fail-closed capacity policy. The exact shipped var_store.real digest is 7149fd79adfc2d87f5acea4b1a693093fa639305f6d4816089ce1e40922604f8. The available reference checkout at 62e09f850f1f713192228cb9031da256033ede93 has init/var_store.c digest 93e2eeb468e27b5cce25ba662067e23983a3236e3c38d1f968b560fef9f042bc. The attempted local build d523ffa956a606cd350d0692eb4e29dba3e472f58fe70da397096bbc0c091f02 has a different text size. That could include compiler differences. Exact deployed serializer equivalence remains unproved. Obtain its matching sources and build recipe or validate against a private matching archive before using a count to authorize any capacity change.

serializer.py creates a read-only reference meter using pack_tree, pack_one and directory timestamps, replacing archive writes with byte accounting and counting regular-file logical lengths. It preserves path and entry encoding, link tracking, ACLs, extended attributes, padding and exclusions. Disk bytes include a header block and rounded body. The 2 GiB slot is a reference constraint. A failed census, skipped or changed content, future cache growth or a different deployed serializer limits its use. This pre-start estimate cannot predict a later successful save. It never grants permission. Host archives and count-only passes agree on metadata, hardlinks and directory time fixtures. The 140 checks include limits, padding, CRC and failed save generation handling.

The synchronous startup sequence after var restore is lapis_count, lapis_cache_init, then launchd. Compare K451 COUNT with K451 RAM and BUDGET, separately from VM page counts (only use VM if kr=0). Budget flags 1/2/4/8/16 indicate invalid filesystem, active limit, copy limit, 1792 MiB store proxy or 256 MiB RAMFS reserve. VM free pages alone cannot establish physical pressure. No thresholds or sandbox entitlements changed.

The helper logs RECEIPT on marker write/close completion. Graphics emits independent START and first successful COMPILED records. Run check-cold.py on a private binary. A separate receipt join handles explicit permission denial on marker open, requires a complete nonwrapped log, empty COLD_READY, matching retained snapshot, ordered initialization, BackBoard first misses and both fresh translations. Absent or malformed evidence remains unverified. A missing file with ENOENT remains distinguishable from sandbox denial. The diagnostic cannot restore visibility to a sandboxed path. No file access is granted. The WARM control reuses C executables exactly (including build tag K451-c), with only the rc mode changed. WARM preserves available contents. Confirm persistence and actual hits before claiming reuse.

## L, intrusive live test

The kernel and test bundle match Active. Only L adds the renderer probes. Select two indexed Isrc writers via the actual small resource feeding Ccl, mip chain and glass. The quad helper reads the live indices and transformed coordinates. It tests at most 16 quads for each of five points per writer. It rejects unsupported transforms, invalid ranges and unmatched points. A contiguous 2×2 window includes edge samples. The archived K450 replay exercised every destination center. The first host test exposed a right-edge omission. With edge handling it covered 4949 and 7980 pixels, three selected points per draw, including source x=1160–1161 and y=2184–2185 for the second writer at (0,0). These are test expectations, never hardcoded selection IDs.

K450 PROBE SRC / FOOT record four RGBA16 words before each selected draw. Slots 14/15 retain first matched alpha windows in place of phase 3 writer summaries, whose details remain in the ring. Match actual shader ISA, sampler, subresource and layout before interpreting audit-live.py. It computes the ideal linear UNORM16 half result and reports the tap alpha range. Rounding near a texel boundary can move the GPU footprint. A robust discrepancy needs a precision margin and evidence of coverage. Shader export values are inferred from the original finite Isrc and observed after attachment storage. There is no direct register readout.

K451 Z tracks depth, stencil enables and always-pass state. K451 SAMPLES wraps only the selected draw in a Gallium occlusion counter. A failed query provides no coverage verdict. Passing samples cannot prove fragment color writes. Query mode can change early Z, force submission and wait. The existing FBD/RT witness stays keyed during the query and again during the small readback flush. Require the actual RT0 BO/generation, mip, layer, dimensions and batch join before using BOUNDS or WB. Reject an earlier XR descriptor. DIRECT checks existing linear, level-zero, layer-zero mapped storage without a second transfer. Negative rc is unavailable. This bypasses the transfer path but shares CPU coherency. It cannot independently prove GPU visibility. No changes to shader semantics, panel policy or kernel completion.

EDGE follows resource read and overwrite candidates forward within this command (32 edges, 16 resources, first 512 operations). Recheck attachment masks, view ranges, intervening writes, generation and swap joins. A candidate edge is not pixel ancestry. Cross-command reuse, unlogged attachments, missing observations, unknown GPU precision or an absent swap join preclude attribution to scanout. Use C as the passive reference and record any timing change.

## I, isolated candidate

I stages both incarnation comparisons on the exact isolated native implementation. Only this kernel changes. Equal sequence in a recreated group requests a clean. Same-incarnation deduplication remains. Unconfirmed IRQ still advances recorded state as in K450. Investigate that policy separately. The host harness exercises concurrent independent slots, serialized teardown/recreation for 200 lifetimes, duplicate waits, sequence wrap, timeout, fatal status and unconfirmed completion. It does not establish safety for an outstanding stale client racing teardown on its own slot.

The same ten draws across eight children retain their order, shader inputs and oracles. STEP numbers follow isolated.py, from entry through resource release. FAULT, REGS, FRAME and SLIDE decode hexadecimal state on SIGSEGV or SIGBUS. The handler uses bounded writes and up to eight frame records in the known main stack. A damaged stack or worker thread may lack a chain. Validate PC against actual image slides before symbolizing. Compare run 7 and later lifetime outcomes to K450. This candidate cannot explain the live freeze without separate evidence.

## Reproduction and validation

Use the original private Ubuntu workspace with the archived dependencies. Use a fresh restricted directory only for a new build. Existing verified output is under artifacts/.gpu-k451-hardware.AWeBpB/{c,warm,l,i}. Original inputs remain intact. No rebuild needed for testing.

```bash
set -eu
umask 077
P=device/experiments/ui-k451-investigation
R=$(mktemp -d artifacts/.gpu-k451-hardware.XXXXXX)
python3 "$P/serializer.py" "$R/meter"
python3 "$P/test-cold.py"
python3 "$P/test-completion.py"
python3 "$P/audit-live.py"
bash "$P/run-451.sh" "$R" c gallium stage validate pack
bash "$P/run-451.sh" "$R" warm stage validate pack
python3 "$P/isolated.py" "$R/kernel" kernel
bash "$P/run-451.sh" "$R" i stage user validate pack
bash "$P/run-451.sh" "$R" l gallium stage user validate
python3 "$P/test-live.py" "$R/l" "$PRIVATE_K450_ACTIVE"
bash "$P/run-451.sh" "$R" l pack
```

mobile.py verifies all four private packages and generates the mobile pages and manifest for a release. Do not regenerate them over a previous release. Validation included the archived native regression log identity, ARM builds, linked components, source guards, host filesystem and ordering tests, v11 descriptor packing, CPU half oracle, mobile rollback tests, APFS inventory deltas and Android tail. All four sets were reconstructed with unzip and gzip and compared byte-for-byte. The shell preparation blocks also ran in temporary host directories. Device commands were never run. A future boot must establish query support, actual descriptor emission, crash reporting, cache state and physical frame progression.

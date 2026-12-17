# K437 isolated LOD test

Diagnostic only. K437 reconstructs verified K436 and changes exactly one
APFS path, `/bin/lapis_content_test`. Kernel, ADT, boot args, modem path,
Metal adapter, Gallium, production sampler, shader inputs, and Android tail
are unchanged. The existing eight non-LOD controls remain.

## Offline build

From the repository root on the Lapis build host, choose a fresh artifact
directory; point BASE to the retained K436 artifact directory:

```sh
BASE=artifacts/.gpu-k436-centered-lods.RE4Nwu
OUT=$(mktemp -d artifacts/.gpu-k437-isolated-lods.XXXXXX)
bash device/experiments/ui-k435-lod-controls/build.sh "$OUT" --isolated-controls
python3 -B device/experiments/ui-k437-isolated-lods/test-offline.py "$BASE" "$OUT"
python3 -B device/experiments/ui-k435-lod-controls/test-native.py "$OUT"
python3 -B device/experiments/ui-k435-lod-controls/package.py "$OUT" --isolated-base "$BASE"
(cd "$OUT" && sha256sum -c SHA256SUMS)
```

The packaged candidate was verified against the retained K436 image
and boot layout. The original and centered fixtures compile to the same
eight AIR inputs, with a separate integer fetch and filtered path.
The host test executes the actual supervisor with simulated signaled and
timed-out children; later cases complete. This does not test Darwin's
signal handler or on-device GPU correctness. The default fatal signal isn't
masked by the optional private PC/LR/address report.

## What to expect

The runner launches 25 separate processes. Cases 12–16 (centered) run first,
then the eight original non-LOD regressions, then cases 00–11. Each LOD case
has its own fresh textures, sampler, pipeline, and process with a 20-second
timeout; the other regressions retain their 60-second timeout. A process
terminated by timeout can log both TIMEOUT and its subsequent SIGKILL.
This isolation does not reproduce a use-after-teardown requiring two
consecutive cases in one process, so seventeen clean runs would not prove
such a fault fixed. A later paired replay may be useful if K437 is stable.

Each child logs bounded steps before/after initialization, pipeline,
encoder, shader resources, draw, submission, fence wait, readback and
validation. A synchronous SIGSEGV or SIGBUS may log signal, si_addr, PC,
LR and last checkpoint on stderr. This is optional evidence, not an
unwound stack. Keep raw fault addresses and logs private. A last completed
marker constrains a code interval, not necessarily the crashing thread.

The known input levels are 3000/3400/3800. LOD cases retain the K436
uniform expectation and also publish the correct position-dependent
oracle. Expected first/center/last lane-0 half bits:

| Case | Operation | Expected |
|---|---|---|
| 00–02 | Integer slot 0, default, levels 0/1/2 | uniformly 3000/3400/3800 respectively; 1/2 previously collapsed to 3000 |
| 03–04 | Integer slot 1, default, levels 1/2 | uniformly 3400/3800 respectively; previously collapsed to 3000 |
| 05–06 | Integer slot 0, permissive, levels 1/2 | uniformly 3400/3800 respectively |
| 07 | Corner constant level 1 | 2c00 / 3400 / 3400 |
| 08 | Corner runtime level 0 | 2800 / 3000 / 3000 |
| 09 | Corner runtime level 1 | 2c00 / 3400 / 3400 |
| 10 | Corner runtime level 2 | 3000 / 3800 / 3800 |
| 11 | Corner linear mip blend 1.5 | 2e00 / 3600 / 3600 |
| 12–16 | Centered constant 1, runtime 0/1/2, blend 1.5 | uniformly 3400, 3000, 3400, 3800, 3600 respectively |

The two axes contribute a 1/2 weight at original output x=0 or y=0, so
the corner contributes 1/4. Compare `spatial_bad` over all 1024 lanes;
uniform mismatches at the known boundary are reported separately. Do not
equate passing K437 centered cases or fences with healthy compositor output.

## Mobile workflow

**Do not write or reboot until the owner explicitly approves and a separate
verified fastboot recovery host plus the exact off-phone stock image and
working cable are available.** Termux cannot help if Android fails to boot.
See [recovery and private transfer guidance](../mobile-lab/README.md).
The preferred delivery is a private compressed file attachment in the
owner's Codex conversation. The locally verified archive is
`k437-isolated-lodsa.img.gz`, 26,923,551 bytes, SHA-256
`c7fa123e83c4a44a3b2a762085ab24de1875ccddf86187202a9f4721efcd0f52`.
The archive is retained on the development host and uses the workspace
file link workflow. Open it from the connected host's Codex Remote
conversation and use Download copy if offered. Four numbered ZIP
parts are also available through the same workflow when needed.

Once the archive is present in Downloads, verify it and expand it to
`/sdcard/Download/LapisLab/images/k437-isolated-lodsa.img`.
The exact verified image is `k437-isolated-lodsa.img`, 67,108,864 bytes,
SHA-256 `93935c70c5a5531a8990a01d273bbcd6b64cac1c00c9f51342780d87f65eb3fb`.
These commands do not rely on environment variables retained after reboot.

```sh
(
  set -eu
  cd /sdcard/Download
  printf '%s  %s\n' c7fa123e83c4a44a3b2a762085ab24de1875ccddf86187202a9f4721efcd0f52 k437-isolated-lodsa.img.gz | sha256sum -c -
  mkdir -p LapisLab/images
  image=LapisLab/images/k437-isolated-lodsa.img
  if [ ! -e "$image" ]; then
    tmp=$(mktemp LapisLab/images/.k437.XXXXXX)
    trap 'rm -f "$tmp"' EXIT
    gzip -dc k437-isolated-lodsa.img.gz > "$tmp"
    test "$(stat -c %s "$tmp")" = 67108864
    printf '%s  %s\n' 93935c70c5a5531a8990a01d273bbcd6b64cac1c00c9f51342780d87f65eb3fb "$tmp" | sha256sum -c -
    mv -n "$tmp" "$image"
  fi
  test "$(stat -c %s "$image")" = 67108864
  printf '%s  %s\n' 93935c70c5a5531a8990a01d273bbcd6b64cac1c00c9f51342780d87f65eb3fb "$image" | sha256sum -c -
)
```

Read-only preflight:

```sh
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/check-device.sh'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh --dry-run /sdcard/Download/LapisLab/images/k437-isolated-lodsa.img 93935c70c5a5531a8990a01d273bbcd6b64cac1c00c9f51342780d87f65eb3fb'
```

Only after approval and verification of independent recovery, flash
interactively and independently compare the full readback to the SHA above
before any physical iOS boot. The script itself does not reboot.

```sh
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/flash-test.sh /sdcard/Download/LapisLab/images/k437-isolated-lodsa.img 93935c70c5a5531a8990a01d273bbcd6b64cac1c00c9f51342780d87f65eb3fb'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'sha256sum /dev/block/by-name/boot_a'
```

After returning to Android, capture the complete, uniquely named SWEETLOG
before restoring:

```sh
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/collect-sweetlog.sh K437'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c '/system/bin/sh /data/data/com.termux/files/home/.lapislab-v1/restore-stock.sh 93935c70c5a5531a8990a01d273bbcd6b64cac1c00c9f51342780d87f65eb3fb'
env -u LD_PRELOAD -u LD_LIBRARY_PATH /product/bin/su -c 'sha256sum /dev/block/by-name/boot_a'
```

The last line must match stock SHA-256
`93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90`.
Attach the new 4,198,400-byte SWEETLOG and its reported SHA-256 in the
owner's private conversation; do not upload logs to GitHub. Include visual
behavior, approximate gesture time, whether the display flickered or showed
a logo, and whether iOS stayed long enough for all child results.

The verified image remains on the build host under
`artifacts/.gpu-k437-isolated-lods.T9OWbD/k437-isolated-lodsa.img`.

## Analyze the returned capture

Run `python3 -B device/experiments/ui-k437-isolated-lods/summarize-k437.py PRIVATE_SWEETLOG`.
The report enumerates the 25 expected processes, retaining missing starts,
incomplete outcomes and timeout/SIGKILL pairs. For each LOD case it reports
the last checkpoint and spatial oracle when present. The output records the
presence of private fault context without printing its addresses. The
defined Store results stay grouped by format and split/shared mode. A
wrapped or partial trace can have missing markers.

#!/usr/bin/env bash
# Preserve renderer/kernel and all original artifacts. Repackage only requested boot mode.
set -euo pipefail
umask 077
source_dir=$(realpath "${1:?verified variant directory}")
out=$(realpath "${2:?fresh directory}")
variant=${3:?isolated|passive|active}
mode=${4:?WARM|RESTORE|COLD}
shift 4
case "$mode" in WARM|RESTORE|COLD) ;; *) exit 2 ;; esac
[[ -z "$(ls -A "$out")" ]]
(cd "$source_dir" && sha256sum -c SHA256SUMS)
for name in kernel.macho cache-init liblapis_gallium.dylib VALIDATED; do
    cp "$source_dir/$name" "$out/$name"
done
cp -a "$source_dir/out" "$out/out"
python3 device/experiments/ui-k450-completion/package.py "$out" "$variant" --mode "$mode" "$@" | tee "$out/package.log"
(cd "$out" && sha256sum -c SHA256SUMS)

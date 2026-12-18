#!/usr/bin/env bash
# Reuse exact archived K448/K439 private inputs. Pass a fresh directory.
set -euo pipefail
umask 077
d=device/experiments/ui-k449-provenance
out=$(realpath "${1:?fresh output directory}")
mode=${2:?late, active or allocator}
case "$mode" in late|active|allocator) ;; *) exit 2 ;; esac
if [ -n "$(ls -A "$out")" ]; then echo 'Output directory must be empty' >&2; exit 2; fi
if [ "$mode" = active ]; then
    late=$(realpath "${3:?verified late build directory}")
    cp "$late/kernel.macho" "$out/kernel.macho"
else
    python3 -B "$d/stage-kernel.py" "$out" "$mode"
    python3 -B "$d/build-kernel.py" "$out" "$mode" > "$out/kernel-build.log" 2>&1
fi
kind=$mode
if [ "$mode" = late ]; then kind=passive; fi
python3 -B "$d/stage-userland.py" "$out" "$kind"
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
export HAKIOS_CA_SOURCE="$out/HakiosMetalCA.m" LAPIS_CORE_SOURCE="$out/lapis_hakios_metal.c"
export LAPIS_CONTENT_TEST_SOURCE="$out/lapis_content_test.m" LAPIS_RT2_SOURCE="$PWD/artifacts/.gpu-k444-spatial.6XiBiq"
bash "$out/build-staged.sh" "$out/liblapis_gallium.dylib" "$out/out" > "$out/build.log" 2>&1
python3 -B "$d/package.py" "$out" "$mode" | tee "$out/package.log"
(cd "$out" && sha256sum -c SHA256SUMS)

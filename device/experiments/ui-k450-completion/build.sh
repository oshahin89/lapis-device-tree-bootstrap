#!/usr/bin/env bash
# Reproducible userland/cache stage, using already verified shared native components.
set -euo pipefail
umask 077
dir=device/experiments/ui-k450-completion
out=$(realpath "${1:?fresh directory}")
variant=${2:?isolated|passive|active}
common=$(realpath "${3:?verified shared Gallium directory}")
kernel=$(realpath "${4:?verified kernel.macho}")
native=$(realpath "${5:?validated native regression log}")
shift 5
case "$variant" in isolated|passive|active) ;; *) exit 2 ;; esac
[[ -z "$(ls -A "$out")" ]]
cp "$kernel" "$out/kernel.macho"
python3 "$dir/stage-userland.py" "$out" "$variant" "$common/liblapis_gallium.dylib"
export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
export HAKIOS_CA_SOURCE="$out/HakiosMetalCA.m" LAPIS_CORE_SOURCE="$out/lapis_hakios_metal.c"
export LAPIS_CONTENT_TEST_SOURCE="$out/lapis_content_test.m" LAPIS_RT2_SOURCE="$PWD/artifacts/.gpu-k444-spatial.6XiBiq"
bash "$out/build-staged.sh" "$out/liblapis_gallium.dylib" "$out/out" > "$out/build.log" 2>&1
bash device/experiments/shader-cache/build-helper.sh "$out/cache-init" "$out/liblapis_gallium.dylib" "K450-$variant"
python3 "$dir/validate.py" "$out" "$variant" "$common" "$native" > "$out/validation.log" 2>&1
python3 "$dir/package.py" "$out" "$variant" "$@" | tee "$out/package.log"
(cd "$out" && sha256sum -c SHA256SUMS)

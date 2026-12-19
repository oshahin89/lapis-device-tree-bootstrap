#!/bin/bash
set -euo pipefail
umask 077
p=device/experiments/ui-k451-investigation
root=$(realpath "${1:?fresh private build root}")
name=${2:?c,warm,l,i}
shift 2
for step in "$@"; do
  dest="$root/$name-$step-$(date +%s%N).log"
  echo "$dest"
  case "$step" in
    gallium)
      common=common; if [[ $name == l ]]; then common=live; fi
      python3 "$p/stage-451.py" "$step" "$name" "$root" >"$dest" 2>&1
      cp "$dest" "$root/$common/build.log";;
    user)
      out="$root/$name"
      export LAPIS_REPO="$PWD" LAPIS_TEST_DEVICE=1 THEOS="$HOME/theos" XNU_CLANG_DIR=/usr/lib/llvm-21/bin
      export HAKIOS_CA_SOURCE="$out/HakiosMetalCA.m" LAPIS_CORE_SOURCE="$out/lapis_hakios_metal.c"
      export LAPIS_CONTENT_TEST_SOURCE="$out/lapis_content_test.m" LAPIS_RT2_SOURCE="$PWD/artifacts/.gpu-k444-spatial.6XiBiq"
      bash "$out/build-staged.sh" "$out/liblapis_gallium.dylib" "$out/out" >"$dest" 2>&1;;
    *) python3 "$p/stage-451.py" "$step" "$name" "$root" >"$dest" 2>&1;;
  esac
  tail -1 "$dest"
done

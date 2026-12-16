#!/bin/bash
# build-mesa26-ios.sh's local twin: the same Mesa 26.3.1 gallium panfrost
# (liblapis_gallium + lapis_galliumtest) built on this Linux machine, so a
# Mesa change does not wait for GitHub's macOS runners.
#  - native CL tools from LLVM 20 + libclc + SPIRV-LLVM-Translator, all
#    unpacked without root into $MESA_HOST (default ~/.local/opt/mesa-host:
#    ~/.local/opt/llvm-20/usr merged with the debs' usr, .pc prefixes fixed);
#  - the iOS cross build with that clang 20, the iPhoneOS 16.5 SDK in
#    reference/sdks and theos' ld64 / install_name_tool / ldid.
# Linked with -fixup_chains: iOS 27 dyld rejects ld64-609's bind opcodes in an
# arm64e-marked image ("bad bind opcode 0x00").
# The output is what CI's lapis-mesa26 artifact holds (signed ad hoc, the test
# linked against the bbfw-slot path); adapt it for iOS 27 as for the artifact.
#
#   tools/mesa/build-mesa26-linux.sh [WORKDIR]     -> WORKDIR/out
set -euo pipefail
VERSION=26.3.1
SHA256=4e4e438eac7b840a9383988cbb7c08dad8041da544b9319fc26d319fa7348961
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
H=${MESA_HOST:-$HOME/.local/opt/mesa-host}
THEOS_BIN=${THEOS:-$HOME/theos}/toolchain/linux/iphone/bin
SDK=${IOS_SDK:-$ROOT/reference/sdks/iPhoneOS16.5.sdk}
VENV=${MESA_VENV:-$HOME/.local/opt/mesa-venv}
W=$(mkdir -p "${1:-$ROOT/build/mesa26-linux}" && cd "${1:-$ROOT/build/mesa26-linux}" && pwd)
cd "$W"

LLVM_BIN=$H/usr/lib/llvm-20/bin
export LD_LIBRARY_PATH=$H/usr/lib/x86_64-linux-gnu:$H/usr/lib/llvm-20/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
export PATH=$VENV/bin:$H/usr/bin:$PATH

# MESA_KEEP=1: keep the configured trees, reapply only the lapis sources
# (incremental: patches26 must already be in, edit the tree's files directly).
if [ "${MESA_KEEP:-0}" != 1 ] || [ ! -d mesa-$VERSION ]; then
	[ -f mesa-$VERSION.tar.xz ] || curl -sL --fail -o mesa-$VERSION.tar.xz https://archive.mesa3d.org/mesa-$VERSION.tar.xz
	echo "$SHA256  mesa-$VERSION.tar.xz" | sha256sum -c --quiet
	rm -rf mesa-$VERSION native build out
	tar xJf mesa-$VERSION.tar.xz
	for p in "$ROOT"/tools/mesa/patches26/*.patch; do
		patch -s --no-backup-if-mismatch -d mesa-$VERSION -p1 < "$p"
	done
fi
rm -rf mesa-$VERSION/src/lapis-drm mesa-$VERSION/src/compiler/air
cp -r "$ROOT/tools/mesa/lapis-drm" mesa-$VERSION/src/lapis-drm
cp -r "$ROOT/tools/mesa/air" mesa-$VERSION/src/compiler/air

COMMON=(-Dplatforms= -Dvulkan-drivers= -Dglx=disabled -Degl=disabled -Dgbm=disabled
	-Dopengl=false -Dgles1=disabled -Dgles2=disabled -Dzstd=disabled -Dxmlconfig=disabled
	-Dexpat=disabled -Dshader-cache=disabled -Dvalgrind=disabled -Dlibunwind=disabled
	-Dglvnd=disabled -Dvideo-codecs= -Dtools= -Dgallium-va=disabled -Dlmsensors=disabled
	-Dbuild-tests=false -Dgallium-drivers=panfrost)

if [ ! -x tools/panfrost_compile ]; then
	echo "== 1: native CL tools"
	cat > native.ini <<INI
[binaries]
c = '$LLVM_BIN/clang'
cpp = '$LLVM_BIN/clang++'
llvm-config = '$LLVM_BIN/llvm-config'
INI
	PKG_CONFIG_PATH=$H/usr/lib/pkgconfig:$H/usr/lib/x86_64-linux-gnu/pkgconfig:$H/usr/share/pkgconfig \
		meson setup native mesa-$VERSION --native-file native.ini --buildtype=release "${COMMON[@]}" \
		-Dllvm=enabled -Dshared-llvm=enabled -Dmesa-clc=enabled -Dprecomp-compiler=enabled \
		> native-setup.log 2>&1 || { tail -60 native-setup.log; exit 1; }
	if ! ninja -C native src/compiler/clc/mesa_clc src/compiler/spirv/vtn_bindgen2 \
		src/panfrost/clc/panfrost_compile > native-ninja.log 2>&1; then
		grep -E "error:|FAILED" native-ninja.log | head -40; tail -30 native-ninja.log; exit 1
	fi
	mkdir -p tools
	cp native/src/compiler/clc/mesa_clc native/src/compiler/spirv/vtn_bindgen2 native/src/panfrost/clc/panfrost_compile tools/
fi
export PATH=$W/tools:$PATH

echo "== 2: iOS"
CFL="'-target', 'arm64-apple-ios16.0', '-isysroot', '$SDK', '-D_DARWIN_C_SOURCE'"
if [ ! -f build/build.ninja ]; then
	cat > cross-ios.ini <<INI
[binaries]
c = ['$LLVM_BIN/clang', $CFL]
cpp = ['$LLVM_BIN/clang++', $CFL]
objc = ['$LLVM_BIN/clang', $CFL]
ar = '$LLVM_BIN/llvm-ar'
strip = '$THEOS_BIN/strip'
pkg-config = 'false'

[built-in options]
c_link_args = ['-fuse-ld=$THEOS_BIN/ld', '-Wl,-fixup_chains']
cpp_link_args = ['-fuse-ld=$THEOS_BIN/ld', '-Wl,-fixup_chains']
objc_link_args = ['-fuse-ld=$THEOS_BIN/ld', '-Wl,-fixup_chains']

[host_machine]
system = 'darwin'
subsystem = 'ios'
cpu_family = 'aarch64'
cpu = 'arm64'
endian = 'little'

[properties]
needs_exe_wrapper = true
INI
	meson setup build mesa-$VERSION --cross-file cross-ios.ini --wrap-mode=nofallback \
		--prefix=/usr/local/lapis --libdir=lib --buildtype=release -Db_ndebug=true "${COMMON[@]}" \
		-Dllvm=disabled -Dmesa-clc=system -Dprecomp-compiler=system -Dshader-cache=enabled > meson-setup.log 2>&1 \
		|| { tail -60 meson-setup.log; exit 1; }
fi
if ! ninja -k 0 -C build src/gallium/targets/lapis/liblapis_gallium.dylib > ninja.log 2>&1; then
	grep -E "error:|FAILED|Undefined|referenced from" ninja.log | sort -u | head -200
	tail -40 ninja.log
	exit 1
fi

rm -rf out && mkdir -p out
LIB=build/src/gallium/targets/lapis/liblapis_gallium.dylib
cp "$LIB" out/
$LLVM_BIN/clang -target arm64-apple-ios16.0 -isysroot "$SDK" -fuse-ld=$THEOS_BIN/ld -Wl,-fixup_chains -O2 -Wall \
	-o out/lapis_galliumtest "$ROOT/tools/lapis_galliumtest/lapis_galliumtest.c" \
	"$LIB" -framework IOKit -framework CoreFoundation
"$THEOS_BIN/install_name_tool" -change @rpath/liblapis_gallium.dylib \
	"${LAPIS_GALLIUM_PATH:-/usr/standalone/update/ICE17.Release.bbfw}" out/lapis_galliumtest
for f in out/*; do "$THEOS_BIN/ldid" -S "$f"; done
ls -la out
"$THEOS_BIN/otool" -L out/lapis_galliumtest out/liblapis_gallium.dylib | head -20
sha256sum out/* | tee out/SHA256.txt

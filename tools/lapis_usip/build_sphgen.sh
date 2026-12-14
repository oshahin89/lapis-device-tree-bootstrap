#!/bin/sh
# builds sphgen for Android (bionic) without the NDK: stub libc.so/libdl.so only for linking.
set -eu
cd "$(dirname "$0")"
T="-target aarch64-linux-android29"; B=${TMPDIR:-/tmp}/sphb; mkdir -p "$B"
printf 'void __libc_init(void){} void printf(void){} void dprintf(void){} void snprintf(void){} void fopen(void){} void fwrite(void){}\nvoid fclose(void){} void malloc(void){} void memset(void){} void open(void){} void mmap(void){} void atoi(void){}\n' > "$B/stubs.c"
echo 'void dlopen(void){} void dlsym(void){} void dlerror(void){}' > "$B/stubsdl.c"
clang $T -w -fPIC -shared -nostdlib -fuse-ld=lld -Wl,-soname,libc.so -o "$B/libc.so" "$B/stubs.c"
clang $T -w -fPIC -shared -nostdlib -fuse-ld=lld -Wl,-soname,libdl.so -o "$B/libdl.so" "$B/stubsdl.c"
clang $T -O2 -fPIE -pie -nostdlib -ffreestanding -fno-stack-protector -fuse-ld=lld \
  -Wl,-dynamic-linker,/system/bin/linker64 -Wl,-e,_start -Wl,-z,max-page-size=16384 -L"$B" -o sphgen sphgen.c -lc -ldl

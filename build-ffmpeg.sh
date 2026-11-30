#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
: "${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to the OpenOrbis SDK directory}"
sdk="$(realpath "$OO_PS4_TOOLCHAIN")"
clang="${CLANG:-clang}"
version=7.1.3
sha256=f0bf043299db9e3caacb435a712fc541fbb07df613c4b893e8b77e67baf3adbe
root="$PWD/build/ffmpeg"
mkdir -p "$root/objects"
cd "$root"
if [[ ! -f "ffmpeg-$version.tar.xz" ]]; then
    curl -fL --retry 2 "https://ffmpeg.org/releases/ffmpeg-$version.tar.xz" -o "ffmpeg-$version.tar.xz.tmp"
    mv "ffmpeg-$version.tar.xz.tmp" "ffmpeg-$version.tar.xz"
fi
printf '%s  %s\n' "$sha256" "ffmpeg-$version.tar.xz" | sha256sum -c -
if [[ ! -d "ffmpeg-$version" ]]; then tar xf "ffmpeg-$version.tar.xz"; fi
cd objects
"../ffmpeg-$version/configure" --prefix="$root/install" --enable-cross-compile \
    --target-os=freebsd --arch=x86_64 --cc="$clang" --ld="$clang" \
    --disable-autodetect --disable-programs --disable-doc --disable-debug --disable-shared \
    --disable-everything --disable-network --disable-avdevice --disable-avfilter \
    --disable-postproc --disable-swscale --disable-x86asm --disable-asm --disable-pthreads \
    --enable-protocol=file --enable-demuxer=mov --enable-decoder=h264,aac --enable-parser=h264,aac \
    --extra-cflags="--target=x86_64-pc-freebsd12-elf -fPIC -isysroot $sdk -isystem $sdk/include" \
    --extra-ldflags="--target=x86_64-pc-freebsd12-elf -fuse-ld=lld -nostdlib -L$sdk/lib -Wl,-e,main" \
    --extra-libs="-lc -lkernel"
# The SDK exports sysctl but lacks the header FFmpeg needs to use it.
sed -i 's/^#define HAVE_SYSCTL 1$/#define HAVE_SYSCTL 0/' config.h
make -j"${JOBS:-8}" install
cp "../ffmpeg-$version/COPYING.LGPLv2.1" "$root/install/FFmpeg-LICENSE.txt"

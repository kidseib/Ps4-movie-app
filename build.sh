#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
: "${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to the OpenOrbis SDK directory}"
sdk="$(realpath "$OO_PS4_TOOLCHAIN")"
tools="$sdk/bin/linux"
clang="${CLANG:-clang}"
lld="${LLD:-ld.lld}"
title_id=OCIN00001
content_id=IV0000-OCIN00001_00-ORBISCINEMA00001
version="$(<VERSION)"
ffmpeg_dir="${FFMPEG_DIR:-$PWD/build/ffmpeg/install}"
if [[ ! -f "$ffmpeg_dir/lib/libavcodec.a" ]]; then
    if [[ -n "${FFMPEG_DIR:-}" ]]; then
        echo "FFMPEG_DIR must point to a PS4 FFmpeg installation" >&2
        exit 1
    fi
    ./build-ffmpeg.sh
fi
ffmpeg_dir="$(realpath "$ffmpeg_dir")"
if [[ ! "$version" =~ ^([0-9])\.([0-9])\.([0-9])$ ]]; then
    echo "VERSION must use three single digits, for example 0.0.1" >&2
    exit 1
fi
# PS4 SFO fields use two digits, a dot, and two digits.
printf -v sfo_version '%02d.%02d' "${BASH_REMATCH[1]}" "$((BASH_REMATCH[2] * 10 + BASH_REMATCH[3]))"

mkdir -p build/stage/sce_sys/about build/stage/sce_module
export DOTNET_BUNDLE_EXTRACT_BASE_DIR="${DOTNET_BUNDLE_EXTRACT_BASE_DIR:-$PWD/build/dotnet}"
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1
python3 art.py build/stage
cp player.html "$ffmpeg_dir/FFmpeg-LICENSE.txt" build/stage/assets/
ffmpeg -hide_banner -loglevel error -y \
    -f lavfi -i 'testsrc2=size=640x352:rate=30' -f lavfi -i 'sine=frequency=440:sample_rate=48000' \
    -t 20 -c:v libx264 -pix_fmt yuv420p -profile:v main -level 3.1 -crf 28 \
    -c:a aac -ac 2 -b:a 96k -movflags +faststart build/stage/assets/test.mp4
for source in main player_server native_player software_decode; do
    "$clang" --target=x86_64-pc-freebsd12-elf -isysroot "$sdk" -isystem "$sdk/include" -isystem "$ffmpeg_dir/include" \
        -std=gnu11 -Wall -Wextra -Werror -O2 -fPIC -funwind-tables -c "$source.c" -o "build/$source.o"
done
"$lld" -m elf_x86_64 -pie --script "$sdk/link.x" --eh-frame-hdr -L"$sdk/lib" \
    -o build/eboot.elf "$sdk/lib/crt1.o" build/main.o build/player_server.o build/native_player.o build/software_decode.o \
    --start-group "$ffmpeg_dir/lib/"{libavformat,libavcodec,libswresample,libavutil}.a --end-group -lc -lkernel -lScePad -lSceVideoOut \
    -lSceUserService -lSceSysmodule -lSceSystemService -lSceCommonDialog -lSceWebBrowserDialog -lSceAvPlayer -lSceAudioOut
"$tools/create-fself" -in=build/eboot.elf -out=build/eboot.oelf --eboot=build/stage/eboot.bin \
    --paid 0x3800000000000011
cp "$sdk/samples/hello_world/sce_sys/about/right.sprx" build/stage/sce_sys/about/
cp "$sdk/samples/hello_world/sce_module/"{libc,libSceFios2}.prx build/stage/sce_module/
cd build/stage
pkg="$tools/PkgTool.Core"
sfo=sce_sys/param.sfo
rm -f "$sfo" "../$content_id.pkg"
"$pkg" sfo_new "$sfo"

integer() { "$pkg" sfo_setentry "$sfo" "$1" --type Integer --maxsize 4 --value "$2"; }
string() { "$pkg" sfo_setentry "$sfo" "$1" --type Utf8 --maxsize "$2" --value "$3"; }
integer APP_TYPE 1
integer ATTRIBUTE 0
integer DOWNLOAD_DATA_SIZE 0
integer SYSTEM_VER 0
string APP_VER 8 "$sfo_version"
string CATEGORY 4 gd
string CONTENT_ID 48 "$content_id"
string TITLE 128 "Orbis Cinema"
string TITLE_ID 12 "$title_id"
string VERSION 8 "$sfo_version"

"$tools/create-gp4" -out=pkg.gp4 --content-id="$content_id" \
    --files="eboot.bin sce_sys/param.sfo sce_sys/icon0.png sce_sys/about/right.sprx assets/menu.rgba assets/player.html assets/test.mp4 assets/FFmpeg-LICENSE.txt sce_module/libc.prx sce_module/libSceFios2.prx"
"$pkg" pkg_build pkg.gp4 ..
"$pkg" pkg_validate "../$content_id.pkg"
mv "../$content_id.pkg" ../"Orbis-Cinema-PS4-v${version}.pkg"

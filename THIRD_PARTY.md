# Third-party software

Orbis Cinema statically links the FFmpeg project libraries libavformat,
libavcodec, libavutil, and libswresample, version 7.1.3. FFmpeg is copyright
its contributors and this library build is licensed under LGPL 2.1 or later.
The package includes the license text at `assets/FFmpeg-LICENSE.txt`.

The corresponding [FFmpeg source archive](https://ffmpeg.org/releases/ffmpeg-7.1.3.tar.xz)
is pinned by SHA-256 in [build-ffmpeg.sh](build-ffmpeg.sh). The script disables
the sysctl feature in the generated configuration because OpenOrbis supplies
the symbol without the required header. The FFmpeg source archive is otherwise
used as published. The host FFmpeg executable used to generate the test clip
is a build tool.

To relink Orbis Cinema with modified libraries, build a compatible FFmpeg
installation with OpenOrbis and pass its directory as `FFMPEG_DIR` when
running `./build.sh`. Include the license text at
`$FFMPEG_DIR/FFmpeg-LICENSE.txt`. Keep the file protocol, MOV demuxer,
H.264 and AAC decoders, and libswresample enabled. See [README](README.md)
for the SDK and tools required to build the application.

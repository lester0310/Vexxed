# FFmpeg

The movies of the PlayStation 2 and Xbox are decoded with parts of [FFmpeg](https://ffmpeg.org). Those of the GameCube need nothing.

## Building it

```bash
tools/build_ffmpeg.sh
cmake --preset release
cmake --build --preset release
```

The script downloads the source of one FFmpeg release, checks its SHA-256 checksum and builds static libraries into `build/ffmpeg`.
They hold the decoders for MPEG-2, WMV2 and the sound of the Xbox, and the reader of `.xmv` files, and nothing else. It needs `curl`,
`make` and a C compiler; on x86, `nasm` makes the decoders faster. CMake takes only this build, never an FFmpeg of the computer.
Without it, the game builds and leaves these movies out.

With FFmpeg 9.1, the script has been run on macOS (Apple Silicon), and every movie of the PlayStation 2 and Xbox images at hand
decoded from start to end. Windows (MSYS2 with the compiler of Visual Studio) and Linux have not been tried.

## Releasing a build that has it

The libraries are under the LGPL 2.1, and the game stays under the MIT license. Whoever gives out a build must:

- say that it uses FFmpeg, which is under the LGPL 2.1, and include `build/ffmpeg/COPYING.LGPLv2.1`;
- offer, next to the download, the source that was used (`build/ffmpeg/ffmpeg-*.tar.xz`) and `tools/build_ffmpeg.sh`;
- let players link the game again with a changed FFmpeg. The source of Vexxed is public, which should cover this: build it as above
  after changing the source of FFmpeg.

Do not add `--enable-gpl` or `--enable-nonfree` to the script. This is not legal advice.

The game loads other libraries of the build computer too, on macOS those of Homebrew (`libpng`, `zstd`, `fmt`, `abseil`). A release has
to bring them along or link them statically, with their licenses.

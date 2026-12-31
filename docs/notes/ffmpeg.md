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
`patch`, `make` and a C compiler; on x86, `nasm` makes the decoders faster. CMake takes only this build, never an FFmpeg of the computer.
Without it, the game builds and leaves these movies out.

For the Android app, `tools/build_ffmpeg.sh android` builds the same parts into `build/ffmpeg-android-arm64-v8a`. It runs on macOS or
Linux and needs `ANDROID_HOME`, with the NDK that `android/app/build.gradle` names. The next build of the app takes the libraries.

Rerun the script after updates to the bundled XMV patch, then configure and build again. The patch allows the final picture
of an XMV packet to use up to four overlapping bytes per audio track within the packet. It preserves the original sound offsets.
If an Xbox ADPCM block has an invalid step index, the reader substitutes 64 samples of silence per channel for that block
and keeps the other blocks. The `xmv` test checks both cases with generated packets when FFmpeg is enabled.

With FFmpeg 9.1, the script has been run on macOS (Apple Silicon), and every movie of the PlayStation 2 and Xbox images at hand
decoded from start to end. Package Vexxed requires the libraries on all three systems with `-DVEXXED_REQUIRE_FFMPEG=ON`.

On Windows, start an MSYS2 shell with `msys2_shell.cmd -msys -use-full-path` from an x64 Visual Studio developer prompt.
Install `make patch diffutils tar xz curl` with pacman, check that `command -v cl.exe` finds Visual Studio, then run
`sh tools/build_ffmpeg.sh` from the repository. Run the CMake commands in the developer prompt. The static libraries
use the Visual Studio names (for example, `avcodec.lib`). Older Windows packages that report missing movie support
need a rebuilt executable, even when running under Proton.

## Releasing a build that has it

The Android app holds the license among its files, and the GitHub workflow puts the source and the script in the folder `FFmpeg` next to the app.

The libraries are under the LGPL 2.1, and the game stays under the MIT license. Whoever gives out a build must:

- say that it uses FFmpeg, which is under the LGPL 2.1, and include `build/ffmpeg/COPYING.LGPLv2.1`;
- offer, next to the download, the source that was used (`build/ffmpeg/ffmpeg-*.tar.xz`) and `tools/build_ffmpeg.sh`;
- let players link the game again with a changed FFmpeg. The source of Vexxed is public, which should cover this: build it as above
  after changing the source of FFmpeg.

Do not add `--enable-gpl` or `--enable-nonfree` to the script. This is not legal advice.

The game loads other libraries of the build computer too, on macOS those of Homebrew (`libpng`, `zstd`, `fmt`, `abseil`). A release has
to bring them along or link them statically, with their licenses.

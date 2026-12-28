#!/bin/sh
# Builds the small FFmpeg that Vexxed plays the movies of the PlayStation 2 and Xbox with: static libraries under the LGPL 2.1, with
# nothing in them but what these movies need. CMake takes it from build/ffmpeg, and never takes another FFmpeg of the computer.
# Run it on macOS or Linux, or on Windows in an MSYS2 shell that has the compiler of Visual Studio on its path. See docs/notes/ffmpeg.md.
#
#   tools/build_ffmpeg.sh
set -eu

version=9.1
# Of ffmpeg-$version.tar.xz. The script refuses any other file.
checksum=1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433

root=$(cd "$(dirname "$0")/.." && pwd)
work="$root/build/ffmpeg-source"
out="$root/build/ffmpeg"
name="ffmpeg-$version"
archive="$work/$name.tar.xz"

mkdir -p "$work"
[ -f "$archive" ] || curl --fail --location --proto '=https' --output "$archive" "https://ffmpeg.org/releases/$name.tar.xz"
if command -v sha256sum >/dev/null; then
  found=$(sha256sum "$archive" | cut -d ' ' -f 1)
else
  found=$(shasum -a 256 "$archive" | cut -d ' ' -f 1)
fi
if [ "$found" != "$checksum" ]; then
  echo "$archive does not have the expected SHA-256 checksum: $found" >&2
  exit 1
fi

rm -rf "${work:?}/$name" "$out"
tar -xf "$archive" -C "$work"
cd "$work/$name"

# Never --enable-gpl or --enable-nonfree: the game is under the MIT license.
set -- --prefix="$out" --enable-static --disable-shared --enable-pic \
  --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network --disable-avdevice --disable-avfilter \
  --enable-demuxer=xmv --enable-parser=mpegvideo --enable-decoder=mpeg2video,wmv2,pcm_s16le,adpcm_ima_xbox
if command -v cl.exe >/dev/null; then
  set -- "$@" --toolchain=msvc
fi
case $(uname -m) in
  x86_64 | i686) command -v nasm >/dev/null || set -- "$@" --disable-x86asm ;; # without nasm it works, but slower
esac
./configure "$@"
make -j "$(getconf _NPROCESSORS_ONLN)"
make install

# What a release has to bring along: see docs/notes/ffmpeg.md.
cp COPYING.LGPLv2.1 "$out/"
cp "$archive" "$out/"
echo "FFmpeg $version is in $out. Configure Vexxed again: cmake --preset release"

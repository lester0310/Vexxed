#!/bin/sh
# Builds the small FFmpeg that Vexxed plays the movies of the PlayStation 2 and Xbox with: static libraries under the LGPL 2.1, with
# nothing in them but what these movies need. CMake takes it from build/ffmpeg, and never takes another FFmpeg of the computer.
# Run it on macOS or Linux, or on Windows in an MSYS2 shell that has the compiler of Visual Studio on its path. See docs/notes/ffmpeg.md.
#
#   tools/build_ffmpeg.sh            for this computer, into build/ffmpeg
#   tools/build_ffmpeg.sh android    for the Android app, into build/ffmpeg-android-arm64-v8a (macOS or Linux, with the NDK)
set -eu

system=${1:-computer}
case $system in
  computer) folder=ffmpeg ;;
  android) folder=ffmpeg-android-arm64-v8a ;;
  *) echo "Usage: $0 [android]" >&2; exit 2 ;;
esac

version=9.1
# Of ffmpeg-$version.tar.xz. The script refuses any other file.
checksum=1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433

root=$(cd "$(dirname "$0")/.." && pwd)
work="$root/build/ffmpeg-source"
out="$root/build/$folder"
name="ffmpeg-$version"
archive="$work/$name.tar.xz"

if [ "$system" = android ]; then
  # The NDK and the oldest Android are those of the app.
  gradle="$root/android/app/build.gradle"
  ndk_version=$(sed -n "s/.*ndkVersion = '\(.*\)'.*/\1/p" "$gradle")
  oldest=$(sed -n 's/.*minSdk = \([0-9]*\).*/\1/p' "$gradle")
  ndk="${ANDROID_HOME:?Set ANDROID_HOME to the folder of the Android SDK}/ndk/$ndk_version"
  bin=$(echo "$ndk"/toolchains/llvm/prebuilt/*/bin)
  if [ ! -x "$bin/aarch64-linux-android$oldest-clang" ]; then
    echo "The NDK $ndk_version is not in $ndk" >&2
    exit 1
  fi
fi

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

source="$work/$system"
rm -rf "${source:?}" "$out"
mkdir -p "$source"
tar -xf "$archive" -C "$source"
cd "$source/$name"

# Keep the XMV changes in the distributed build script alongside the original source.
patch -p0 <<'XMV_PATCH'
--- libavformat/xmv.c
+++ libavformat/xmv.c
@@ -457,6 +457,21 @@
     if (result <= 0)
         return result;
 
+    /* Vexxed: a video tail can overwrite the first ADPCM predictor.
+     * A bad step index would discard every remaining block in this slice.
+     * Silence only the affected 64-sample block, preserving its duration. */
+    if (audio->codec_id == AV_CODEC_ID_ADPCM_IMA_XBOX) {
+        for (unsigned off = 0; off + audio->block_align <= pkt->size; off += audio->block_align) {
+            for (unsigned ch = 0; ch < audio->channels; ++ch) {
+                if (AV_RL16(pkt->data + off + 4 * ch + 2) > 88) {
+                    av_log(s, AV_LOG_WARNING, "Concealing invalid Xbox ADPCM block at %"PRId64"\n",
+                           pkt->pos + off);
+                    memset(pkt->data + off, 0, audio->block_align);
+                    break;
+                }
+            }
+        }
+    }
     pkt->stream_index = audio->stream_index;
 
     /* Advance offset */
@@ -488,8 +503,16 @@
     frame_size      = (frame_header & 0x1FFFF) * 4 + 4;
     frame_timestamp = (frame_header >> 17);
 
-    if ((frame_size + 4) > video->data_size)
-        return AVERROR_INVALIDDATA;
+    if (frame_size + 4 > video->data_size) {
+        /* Vexxed: the four bytes deducted per track above can overlap
+         * the final video frame. Keep the original audio offsets. */
+        unsigned overlap = frame_size + 4 - video->data_size;
+        if (video->current_frame + 1 != video->frame_count ||
+            overlap > 4U * xmv->audio_track_count ||
+            video->data_offset + frame_size + 4 > xmv->next_packet_offset)
+            return AVERROR_INVALIDDATA;
+        video->data_size += overlap;
+    }
 
     /* Get the packet data */
     result = av_get_packet(pb, pkt, frame_size);
XMV_PATCH

# Never --enable-gpl or --enable-nonfree: the game is under the MIT license.
set -- --prefix="$out" --enable-static --disable-shared --enable-pic \
  --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network --disable-avdevice --disable-avfilter \
  --enable-demuxer=xmv --enable-parser=mpegvideo --enable-decoder=mpeg2video,wmv2,pcm_s16le,adpcm_ima_xbox
if [ "$system" = android ]; then
  set -- "$@" --enable-cross-compile --target-os=android --arch=aarch64 --cc="$bin/aarch64-linux-android$oldest-clang" \
    --ar="$bin/llvm-ar" --nm="$bin/llvm-nm" --ranlib="$bin/llvm-ranlib" --strip="$bin/llvm-strip"
elif command -v cl.exe >/dev/null; then
  # Match the release preset's dynamic Visual C++ runtime.
  set -- "$@" --toolchain=msvc --extra-cflags=-MD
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
if [ "$system" = android ]; then
  echo "FFmpeg $version is in $out. The next build of the app takes it."
else
  echo "FFmpeg $version is in $out. Configure Vexxed again: cmake --preset release"
fi

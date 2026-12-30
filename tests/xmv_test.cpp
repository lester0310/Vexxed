// Verify the bundled movie codecs and exercise the XMV demuxer without disc files.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
struct Input {
  std::vector<unsigned char> data;
  int pos = 0;

  void Word(unsigned n) {
    for (int i = 0; i < 4; ++i)
      data.push_back(static_cast<unsigned char>(n >> (8 * i)));
  }

  static int Read(void* self, unsigned char* out, int size) {
    auto& in = *static_cast<Input*>(self);
    size = std::min(size, static_cast<int>(in.data.size()) - in.pos);
    if (!size)
      return AVERROR_EOF;
    std::memcpy(out, in.data.data() + in.pos, size);
    in.pos += size;
    return size;
  }
};

// Two pictures, four stereo blocks. Vary the last picture's declared size
// independently of the audio header. Keep a valid block after the bad one.
bool Check(unsigned overlap, bool badIndex) {
  Input in;
  constexpr unsigned block = 72, size = 48 + 16 + 16 + 4 * block;
  for (unsigned word : {size, size, size, 0x584D5658u, 4u, 640u, 480u, 66u, 1u, 0x20069u, 32000u, 4u})
    in.Word(word);
  in.Word(0);
  in.Word((2u << 23) | 20u);
  in.Word(0);
  in.Word(4 * block);
  in.Word(0);
  in.Word(1);
  in.Word(overlap / 4);
  in.Word(2);
  for (unsigned i = 0; i < 4; ++i) {
    in.Word(i + 1);
    in.Word(i == 1 && badIndex ? 89u << 16 : 88u << 16);
    in.data.resize(in.data.size() + block - 8);
  }

  auto* io = avio_alloc_context(static_cast<unsigned char*>(av_malloc(1024)), 1024, 0, &in, Input::Read, nullptr, nullptr);
  auto* format = avformat_alloc_context();
  format->pb = io;
  auto* packet = av_packet_alloc();
  bool ok = avformat_open_input(&format, nullptr, av_find_input_format("xmv"), nullptr) == 0;
  int count = 0, result = 0;
  while (ok && (result = av_read_frame(format, packet)) == 0) {
    ok = packet->stream_index == count % 2;
    if (count % 2) {
      ok = ok && packet->size == 2 * block;
      if (ok) {
        const auto* expected = in.data.data() + 80 + (count / 2) * 2 * block;
        ok = std::memcmp(packet->data, expected, block) == 0;
        if (count == 1 && badIndex)
          ok = ok && std::all_of(packet->data + block, packet->data + 2 * block, [](auto b) { return b == 0; });
        else
          ok = ok && std::memcmp(packet->data + block, expected + block, block) == 0;
      }
    } else {
      ok = ok && packet->size == static_cast<int>(4 + (count ? overlap : 0));
    }
    ++count;
    av_packet_unref(packet);
  }
  av_packet_free(&packet);
  avformat_close_input(&format);
  av_freep(&io->buffer);
  avio_context_free(&io);
  return ok && (overlap > 4 ? count == 2 && result == AVERROR_INVALIDDATA : count == 4 && result == AVERROR_EOF);
}
} // namespace

int main() {
  for (const auto codec : {AV_CODEC_ID_WMV2, AV_CODEC_ID_ADPCM_IMA_XBOX, AV_CODEC_ID_PCM_S16LE, AV_CODEC_ID_MPEG2VIDEO})
    if (!avcodec_find_decoder(codec)) {
      std::fprintf(stderr, "Missing movie decoder: %s\n", avcodec_get_name(codec));
      return 1;
    }
  for (unsigned overlap : {0u, 4u, 8u})
    for (bool bad : {false, true})
      if (!Check(overlap, bad)) {
        std::printf("XMV failure with %u overlapping bytes, bad index %d\n", overlap, bad);
        return 1;
      }
}

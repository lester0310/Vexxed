// The movies of the other consoles, decoded with FFmpeg.
//
// Xbox: .xmv files (WMV2 pictures), which FFmpeg reads by itself.
// PlayStation 2: .pss files, an MPEG program stream with MPEG-2 pictures. FFmpeg does not know their sound, so the stream is taken
// apart here. Sound is in the packets of kind 0xBD, after 4 bytes of each: first "SShd", then u32 size of the header, u32 kind (1:
// 16-bit samples), u32 rate, u32 channels, u32 bytes of one channel before the next one has its turn; then "SSbd", u32 size, and
// the samples. All numbers are little-endian.
#include "movie_source.hpp"

#ifdef VEXXED_FFMPEG

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <cstring>
#include <deque>
#include <limits>
#include <utility>

namespace vexxed {
namespace {

constexpr int kWidth = 640, kHeight = 480; // the movies are for a picture of this shape, whatever their own size is
constexpr std::uint32_t kNotKnown = std::numeric_limits<std::uint32_t>::max();

struct Free {
  void operator()(AVCodecContext* p) const { avcodec_free_context(&p); }
  void operator()(AVFrame* p) const { av_frame_free(&p); }
  void operator()(AVPacket* p) const { av_packet_free(&p); }
  void operator()(AVCodecParserContext* p) const { av_parser_close(p); }
  void operator()(SwsContext* p) const { sws_freeContext(p); }
  void operator()(SwrContext* p) const { swr_free(&p); }
  void operator()(AVFormatContext* p) const { avformat_close_input(&p); }
  void operator()(AVIOContext* p) const {
    av_freep(&p->buffer);
    avio_context_free(&p);
  }
};
template <typename T>
using Owned = std::unique_ptr<T, Free>;

// What both kinds share: the video decoder, and the pictures and sound that wait to be taken.
class FfmpegMovie : public MovieSource {
public:
  bool HasNext() const override { return !m_pictures.empty() || !m_isAtEnd; }

  std::optional<std::vector<std::uint8_t>> ReadNext(std::uint32_t, std::vector<std::int16_t>* sound, std::string& error) override {
    Fill(error);
    if (m_pictures.empty())
      return std::nullopt;
    std::vector<std::uint8_t> picture = std::move(m_pictures.front());
    m_pictures.pop_front();
    ++m_count;
    Fill(error); // so that the end is known with the last picture
    const bool isLast = m_pictures.empty() && m_isAtEnd;
    if (isLast)
      m_info.pictures = m_count;
    // The sound goes with its pictures, although the file can have it far ahead of them: the mixer has room for one second.
    std::size_t now = m_sound.size();
    if (!isLast && m_info.rate != 0)
    {
      const std::size_t due = 2 * static_cast<std::size_t>((m_count / static_cast<double>(m_info.picturesPerSecond) + 0.1) * m_info.rate);
      now = std::min(now, due - std::min(due, m_given));
    }
    if (sound)
      sound->insert(sound->end(), m_sound.begin(), m_sound.begin() + static_cast<std::ptrdiff_t>(now));
    m_sound.erase(m_sound.begin(), m_sound.begin() + static_cast<std::ptrdiff_t>(now));
    m_given += now;
    return picture;
  }

  // The graphics chip wants blocks of 4 x 4 points: first their 16 pairs of opacity and red, then those of green and blue.
  bool Show(const std::vector<std::uint8_t>& picture, Texture& out, std::string&) override {
    out.format = Texture::Format::RGBA8;
    out.width = kWidth;
    out.height = kHeight;
    out.levels = 1;
    out.pixels.resize(std::size_t{kWidth} * kHeight * 4);
    std::uint8_t* block = out.pixels.data();
    for (int top = 0; top < kHeight; top += 4)
      for (int left = 0; left < kWidth; left += 4, block += 64)
        for (int i = 0; i < 16; ++i) {
          const std::uint8_t* const rgba = picture.data() + (static_cast<std::size_t>(top + i / 4) * kWidth + left + i % 4) * 4;
          block[2 * i] = 0xFF;
          block[2 * i + 1] = rgba[0];
          block[32 + 2 * i] = rgba[1];
          block[33 + 2 * i] = rgba[2];
        }
    return true;
  }

protected:
  // Reads more of the file. Returns false at its end.
  virtual bool ReadMore(std::string& error) = 0;

  void Fill(std::string& error) {
    while (m_pictures.empty() && !m_isAtEnd) {
      if (ReadMore(error))
        continue;
      Decode(nullptr); // what the decoder still holds
      m_isAtEnd = true;
    }
  }

  void Decode(const AVPacket* packet) {
    if (avcodec_send_packet(m_video.get(), packet) < 0)
      return; // a damaged picture is left out
    while (avcodec_receive_frame(m_video.get(), m_frame.get()) == 0) {
      const auto format = static_cast<AVPixelFormat>(m_frame->format);
      m_scale.reset(sws_getCachedContext(m_scale.release(), m_frame->width, m_frame->height, format, kWidth, kHeight, AV_PIX_FMT_RGBA,
                                         SWS_BILINEAR, nullptr, nullptr, nullptr));
      if (!m_scale)
        continue;
      std::vector<std::uint8_t> picture(std::size_t{kWidth} * kHeight * 4);
      std::uint8_t* rows[4] = {picture.data()};
      const int strides[4] = {kWidth * 4};
      sws_scale(m_scale.get(), m_frame->data, m_frame->linesize, 0, m_frame->height, rows, strides);
      // A picture that did not change is not decoded again: the one before is repeated until the time of this one.
      if (m_perSecond > 0 && m_frame->best_effort_timestamp != AV_NOPTS_VALUE) {
        const auto place = static_cast<std::int64_t>(static_cast<double>(m_frame->best_effort_timestamp) * m_perSecond + 0.5);
        while (!m_last.empty() && m_made < place) {
          m_pictures.push_back(m_last);
          ++m_made;
        }
        m_last = picture;
      }
      m_pictures.push_back(std::move(picture));
      ++m_made;
    }
  }

  // The first picture tells what the movie is like.
  bool Begin(std::string& error) {
    m_info.width = kWidth;
    m_info.height = kHeight;
    m_info.pictures = kNotKnown;
    Fill(error);
    if (m_pictures.empty()) {
      if (error.empty())
        error = "the movie has no pictures";
      return false;
    }
    const AVRational rate = m_video->framerate;
    m_info.picturesPerSecond = rate.num > 0 && rate.den > 0 ? static_cast<float>(av_q2d(rate)) : 30000.0f / 1001;
    m_info.tracks = 1;
    return true;
  }

  Owned<AVCodecContext> m_video;
  Owned<AVFrame> m_frame{av_frame_alloc()};
  Owned<AVPacket> m_packet{av_packet_alloc()};
  Owned<SwsContext> m_scale;
  std::deque<std::vector<std::uint8_t>> m_pictures;
  std::vector<std::int16_t> m_sound;
  std::vector<std::uint8_t> m_last; // the picture before, for those that are repeated
  double m_perSecond = 0;           // pictures that one step of the file's times stands for; 0: it has no times
  std::int64_t m_made = 0;          // pictures so far
  std::uint32_t m_count = 0;
  std::size_t m_given = 0; // numbers of the sound that were handed out
  bool m_isAtEnd = false;
};

class PlayStationMovie : public FfmpegMovie {
public:
  PlayStationMovie(TreeArchive::Reader read, std::uint32_t size) : m_read(std::move(read)), m_size(size) {}

  bool Open(std::string& error) {
    const AVCodec* const codec = avcodec_find_decoder(AV_CODEC_ID_MPEG2VIDEO);
    m_video.reset(codec ? avcodec_alloc_context3(codec) : nullptr);
    m_parser.reset(av_parser_init(AV_CODEC_ID_MPEG2VIDEO));
    if (!m_video || !m_parser || avcodec_open2(m_video.get(), codec, nullptr) < 0) {
      error = "FFmpeg cannot decode MPEG-2";
      return false;
    }
    if (!Begin(error))
      return false;
    // The player asks for the rate of the sound at once, and the first of it can come after the first picture.
    while (m_info.rate == 0 && m_pictures.size() < 30 && ReadMore(error)) {
    }
    return error.empty();
  }

private:
  // At least `count` bytes of the file from m_at on, or nothing at its end
  const std::uint8_t* Bytes(std::size_t count) {
    if (m_at + count > m_held) {
      m_buffer.erase(m_buffer.begin(), m_buffer.begin() + static_cast<std::ptrdiff_t>(m_at));
      m_held -= m_at;
      m_at = 0;
      const std::size_t more = std::min<std::size_t>(std::max<std::size_t>(count, 1 << 18), m_size - m_next);
      m_buffer.resize(m_held + more);
      if (more != 0 && !m_read(m_next, m_buffer.data() + m_held, static_cast<std::uint32_t>(more)))
        return nullptr;
      m_next += static_cast<std::uint32_t>(more);
      m_held += more;
    }
    return m_at + count <= m_held ? m_buffer.data() + m_at : nullptr;
  }

  bool ReadMore(std::string& error) override {
    while (const std::uint8_t* p = Bytes(6)) {
      if (p[0] != 0 || p[1] != 0 || p[2] != 1) {
        ++m_at;
        continue;
      }
      const std::uint8_t kind = p[3];
      if (kind == 0xB9)
        break; // the end of the stream
      if (kind == 0xBA) { // the head of a pack
        if (!(p = Bytes(14)))
          break;
        m_at += 14 + (p[13] & 7);
        continue;
      }
      const std::size_t length = 6 + (std::size_t{p[4]} << 8 | p[5]);
      if (!(p = Bytes(length)))
        break;
      m_at += length;
      if ((kind != 0xE0 && kind != 0xBD) || length < 9 || 9u + p[8] > length)
        continue;
      const std::uint8_t* const data = p + 9 + p[8];
      const std::size_t size = length - 9 - p[8];
      if (kind == 0xE0) {
        Parse(data, size);
        return true;
      }
      if (size > 4)
        AddSound(data + 4, size - 4, error);
    }
    Parse(nullptr, 0); // the last picture
    return false;
  }

  void Parse(const std::uint8_t* data, std::size_t size) {
    // The parser may read a little past the end.
    std::vector<std::uint8_t> padded(size + AV_INPUT_BUFFER_PADDING_SIZE);
    if (size != 0)
      std::memcpy(padded.data(), data, size);
    const std::uint8_t* at = padded.data();
    do {
      std::uint8_t* out = nullptr;
      int length = 0;
      const int used = av_parser_parse2(m_parser.get(), m_video.get(), &out, &length, size ? at : nullptr, static_cast<int>(size),
                                        AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
      if (used < 0)
        return;
      at += used;
      size -= std::min<std::size_t>(size, static_cast<std::size_t>(used));
      if (length != 0) {
        m_packet->data = out;
        m_packet->size = length;
        Decode(m_packet.get());
      }
    } while (size != 0);
  }

  void AddSound(const std::uint8_t* data, std::size_t size, std::string& error) {
    m_raw.insert(m_raw.end(), data, data + size);
    const auto little = [this](std::size_t at) {
      return m_raw[at] | std::uint32_t{m_raw[at + 1]} << 8 | std::uint32_t{m_raw[at + 2]} << 16 | std::uint32_t{m_raw[at + 3]} << 24;
    };
    if (m_interleave == 0) {
      if (m_raw.size() < 40)
        return;
      if (std::memcmp(m_raw.data(), "SShd", 4) != 0 || little(8) != 1 || little(16) == 0 || little(16) > 2 || little(20) < 2) {
        error = "the movie has sound of an unknown kind";
        m_raw.clear();
        return;
      }
      m_info.rate = little(12);
      m_info.channels = little(16);
      m_interleave = little(20) & ~1u;
      m_raw.erase(m_raw.begin(), m_raw.begin() + 40);
    }
    const std::size_t block = std::size_t{m_interleave} * m_info.channels;
    std::size_t at = 0;
    for (; at + block <= m_raw.size(); at += block)
      for (std::size_t i = 0; i < m_interleave; i += 2)
        for (std::size_t side = 0; side < 2; ++side) {
          const std::size_t from = at + std::min<std::size_t>(side, m_info.channels - 1) * m_interleave + i;
          m_sound.push_back(static_cast<std::int16_t>(m_raw[from] | m_raw[from + 1] << 8));
        }
    m_raw.erase(m_raw.begin(), m_raw.begin() + static_cast<std::ptrdiff_t>(at));
  }

  TreeArchive::Reader m_read;
  std::uint32_t m_size, m_next = 0; // the place in the file of what is read next
  std::vector<std::uint8_t> m_buffer, m_raw;
  std::size_t m_at = 0, m_held = 0;
  std::uint32_t m_interleave = 0; // 0: the head of the sound has not been read
  Owned<AVCodecParserContext> m_parser;
};

class XboxMovie : public FfmpegMovie {
public:
  XboxMovie(TreeArchive::Reader read, std::uint32_t size) : m_read(std::move(read)), m_size(size) {}

  bool Open(std::string& error) {
    constexpr int kBuffer = 1 << 16;
    auto* const buffer = static_cast<std::uint8_t*>(av_malloc(kBuffer));
    m_io.reset(avio_alloc_context(buffer, kBuffer, 0, this, &ReadFile, nullptr, &SeekFile));
    AVFormatContext* format = avformat_alloc_context();
    error = "the movie cannot be read";
    if (!m_io || !format)
      return false;
    format->pb = m_io.get();
    if (avformat_open_input(&format, nullptr, nullptr, nullptr) < 0)
      return false; // it has freed `format`
    m_format.reset(format);
    if (avformat_find_stream_info(format, nullptr) < 0)
      return false;
    const auto open = [format](AVMediaType kind, int& stream) {
      const AVCodec* codec = nullptr;
      stream = av_find_best_stream(format, kind, -1, -1, &codec, 0);
      Owned<AVCodecContext> context(stream >= 0 ? avcodec_alloc_context3(codec) : nullptr);
      if (!context || avcodec_parameters_to_context(context.get(), format->streams[stream]->codecpar) < 0 ||
          avcodec_open2(context.get(), codec, nullptr) < 0)
        context.reset();
      return context;
    };
    m_video = open(AVMEDIA_TYPE_VIDEO, m_videoStream);
    if (!m_video)
      return false;
    AVStream* const video = format->streams[m_videoStream];
    m_video->framerate = av_guess_frame_rate(format, video, nullptr);
    m_video->pkt_timebase = video->time_base;
    m_perSecond = av_q2d(video->time_base) * av_q2d(m_video->framerate);
    if ((m_audio = open(AVMEDIA_TYPE_AUDIO, m_audioStream))) {
      SwrContext* convert = nullptr;
      const AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
      if (swr_alloc_set_opts2(&convert, &stereo, AV_SAMPLE_FMT_S16, m_audio->sample_rate, &m_audio->ch_layout, m_audio->sample_fmt,
                              m_audio->sample_rate, 0, nullptr) == 0 &&
          swr_init(convert) == 0) {
        m_convert.reset(convert);
        m_info.rate = static_cast<std::uint32_t>(m_audio->sample_rate);
        // Report the source layout. ReadNext still returns stereo for the mixer.
        m_info.channels = static_cast<std::uint32_t>(m_audio->ch_layout.nb_channels);
      } else
        swr_free(&convert);
    }
    error.clear();
    return Begin(error);
  }

private:
  static int ReadFile(void* self, std::uint8_t* out, int wanted) {
    auto& movie = *static_cast<XboxMovie*>(self);
    const std::uint32_t n = std::min(static_cast<std::uint32_t>(wanted), movie.m_size - movie.m_at);
    if (n == 0 || !movie.m_read(movie.m_at, out, n))
      return AVERROR_EOF;
    movie.m_at += n;
    return static_cast<int>(n);
  }

  static std::int64_t SeekFile(void* self, std::int64_t offset, int from) {
    auto& movie = *static_cast<XboxMovie*>(self);
    if (from == AVSEEK_SIZE)
      return movie.m_size;
    const std::int64_t place = offset + (from == SEEK_CUR ? movie.m_at : from == SEEK_END ? movie.m_size : 0);
    if (place < 0 || place > movie.m_size)
      return AVERROR(EINVAL);
    movie.m_at = static_cast<std::uint32_t>(place);
    return place;
  }

  bool ReadMore(std::string& error) override {
    const int result = av_read_frame(m_format.get(), m_packet.get());
    if (result < 0) {
      if (result != AVERROR_EOF)
        error = "cannot read the next Xbox movie packet";
      return false;
    }
    if (m_packet->stream_index == m_videoStream)
      Decode(m_packet.get());
    else if (m_convert && m_packet->stream_index == m_audioStream) {
      int status = avcodec_send_packet(m_audio.get(), m_packet.get());
      while (status == 0) {
        status = avcodec_receive_frame(m_audio.get(), m_frame.get());
        if (status < 0)
          break;
        const std::size_t before = m_sound.size();
        m_sound.resize(before + static_cast<std::size_t>(m_frame->nb_samples) * 2);
        auto* out = reinterpret_cast<std::uint8_t*>(m_sound.data() + before);
        const int done = swr_convert(m_convert.get(), &out, m_frame->nb_samples, m_frame->extended_data, m_frame->nb_samples);
        m_sound.resize(before + static_cast<std::size_t>(std::max(done, 0)) * 2);
        if (done < 0) {
          error = "cannot convert Xbox movie audio to stereo";
          break;
        }
      }
      if (status < 0 && status != AVERROR(EAGAIN))
        error = "cannot decode Xbox movie audio";
    }
    av_packet_unref(m_packet.get());
    return true;
  }

  TreeArchive::Reader m_read;
  std::uint32_t m_size, m_at = 0;
  Owned<AVIOContext> m_io; // lives longer than the format, which reads through it
  Owned<AVFormatContext> m_format;
  Owned<AVCodecContext> m_audio;
  Owned<SwrContext> m_convert;
  int m_videoStream = -1, m_audioStream = -1;
};

} // namespace

std::unique_ptr<MovieSource> OpenFfmpegMovie(TreeArchive::Reader read, std::uint32_t size, bool isPlayStation2, std::string& error) {
  av_log_set_level(isPlayStation2 ? AV_LOG_ERROR : AV_LOG_WARNING);
  if (isPlayStation2) {
    auto movie = std::make_unique<PlayStationMovie>(std::move(read), size);
    return movie->Open(error) ? std::move(movie) : nullptr;
  }
  auto movie = std::make_unique<XboxMovie>(std::move(read), size);
  return movie->Open(error) ? std::move(movie) : nullptr;
}

} // namespace vexxed

#else

namespace vexxed {

std::unique_ptr<MovieSource> OpenFfmpegMovie(TreeArchive::Reader, std::uint32_t, bool, std::string& error) {
  error = "this build of Vexxed leaves out the movies of the PlayStation 2 and Xbox";
  return nullptr;
}

} // namespace vexxed

#endif

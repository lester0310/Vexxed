#include "movie_file.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace vexxed {
namespace {

constexpr std::uint32_t kPartHeader = 8; // of each picture, before the sizes of its parts

std::uint32_t Big32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) << 24 | static_cast<std::uint32_t>(p[1]) << 16 | static_cast<std::uint32_t>(p[2]) << 8 | p[3];
}
std::int16_t Signed16(const std::uint8_t* p) { return static_cast<std::int16_t>(p[0] << 8 | p[1]); }

} // namespace

std::optional<MovieFile> MovieFile::Open(TreeArchive::Reader read, std::uint32_t size, std::string& error) {
  constexpr std::uint32_t kVersion = 0x11000, kLargest = 4 * 1024 * 1024;
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  std::array<std::uint8_t, 0x30> header;
  if (size < header.size() || !read(0, header.data(), header.size()))
    return fail("the movie is too short");
  const std::uint8_t* p = header.data();
  if (p[0] != 'T' || p[1] != 'H' || p[2] != 'P' || p[3] != 0)
    return fail("this is not a movie");
  if (Big32(p + 4) != kVersion)
    return fail("the movie has an unknown version");

  MovieFile movie(std::move(read), size);
  Info& info = movie.m_info;
  movie.m_largest = Big32(p + 0x08);
  info.picturesPerSecond = std::bit_cast<float>(Big32(p + 0x10));
  info.pictures = Big32(p + 0x14);
  movie.m_length = Big32(p + 0x18);
  movie.m_place = Big32(p + 0x28);
  if (movie.m_largest == 0 || movie.m_largest > kLargest || info.pictures == 0)
    return fail("the header of the movie is damaged");
  if (!(info.picturesPerSecond >= 1 && info.picturesPerSecond <= 120)) // also if it is not a number
    return fail("the speed of the movie is unknown");

  std::array<std::uint8_t, 20> parts;
  std::uint32_t place = Big32(p + 0x20);
  const auto next = [&](std::uint8_t* out, std::uint32_t count) {
    if (place > size || count > size - place || !movie.m_read(place, out, count))
      return false;
    place += count;
    return true;
  };
  if (!next(parts.data(), parts.size()))
    return fail("the header of the movie is damaged");
  // Every movie has its pictures first, then perhaps its sound.
  const std::uint32_t count = Big32(parts.data());
  if (count < 1 || count > 2 || parts[4] != 0 || (count == 2 && parts[5] != 1))
    return fail("the movie has unknown parts");
  std::array<std::uint8_t, 12> picture;
  if (!next(picture.data(), picture.size()))
    return fail("the header of the movie is damaged");
  const std::uint32_t width = Big32(picture.data()), height = Big32(picture.data() + 4);
  constexpr std::uint32_t kLongest = 1024; // of the GameCube's textures
  if (width == 0 || height == 0 || width > kLongest || height > kLongest || width % 16 != 0 || height % 16 != 0 || Big32(picture.data() + 8) != 0)
    return fail("the pictures of the movie have an unknown size or kind");
  info.width = static_cast<std::uint16_t>(width);
  info.height = static_cast<std::uint16_t>(height);
  if (count == 2) {
    std::array<std::uint8_t, 16> sound;
    if (!next(sound.data(), sound.size()))
      return fail("the header of the movie is damaged");
    info.channels = Big32(sound.data());
    info.rate = Big32(sound.data() + 4);
    info.samples = Big32(sound.data() + 8);
    info.tracks = Big32(sound.data() + 12);
    constexpr std::uint32_t kMostTracks = 16;
    if (info.channels < 1 || info.channels > 2 || info.rate < 8000 || info.rate > 96000 || info.tracks < 1 || info.tracks > kMostTracks)
      return fail("the sound of the movie has an unknown format");
  }
  return movie;
}

std::optional<MovieFile::Part> MovieFile::ReadNext(std::string& error) {
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  if (!HasNext())
    return fail("the movie has ended");
  const std::uint32_t header = kPartHeader + (m_info.tracks != 0 ? 8 : 4);
  if (m_length < header || m_length > m_largest || m_place > m_size || m_length > m_size - m_place)
    return fail("the movie is damaged");
  m_memory.resize(m_length);
  if (!m_read(m_place, m_memory.data(), m_length))
    return fail("the movie cannot be read");
  const std::uint8_t* p = m_memory.data();
  const std::uint32_t pixels = Big32(p + 8), sound = m_info.tracks != 0 ? Big32(p + 12) : 0;
  std::uint32_t left = m_length - header;
  if (pixels > left)
    return fail("the movie is damaged");
  left -= pixels;
  if (m_info.tracks != 0 && sound > left / m_info.tracks)
    return fail("the movie is damaged");

  Part part;
  const std::uint8_t* from = p + header;
  part.pixels.assign(from, from + pixels);
  from += pixels;
  for (std::uint32_t i = 0; i < m_info.tracks; ++i, from += sound)
    part.sound.emplace_back(from, from + sound);
  m_place += m_length; // inside the file, so this cannot be too large
  m_length = Big32(p);
  ++m_number;
  return part;
}

bool DecodeMovieSound(const std::vector<std::uint8_t>& data, std::uint32_t channels, std::vector<std::int16_t>& samples, std::string& error) {
  constexpr std::size_t kHeader = 80, kGroup = 8, kInGroup = 14;
  const auto fail = [&] {
    error = "the sound of the movie is damaged";
    return false;
  };
  if (data.size() < kHeader || channels < 1 || channels > 2)
    return fail();
  const std::uint8_t* const p = data.data();
  const std::size_t size = Big32(p), count = Big32(p + 4);
  if (size > (data.size() - kHeader) / channels || count > size / kGroup * kInGroup + kInGroup)
    return fail();
  // The last group can be shorter: each two samples need one more byte.
  const std::size_t rest = count % kInGroup;
  if (count / kInGroup * kGroup + (rest != 0 ? 1 + (rest + 1) / 2 : 0) > size)
    return fail();
  const std::size_t start = samples.size();
  samples.resize(start + 2 * count);
  for (std::uint32_t channel = 0; channel < channels; ++channel) {
    const std::uint8_t* const coefficients = p + 8 + 32 * channel;
    const std::uint8_t* const group = p + kHeader + size * channel;
    int last = Signed16(p + 72 + 4 * channel), beforeLast = Signed16(p + 74 + 4 * channel);
    int scale = 0, first = 0, second = 0;
    for (std::size_t i = 0; i < count; ++i) {
      const std::uint8_t* const g = group + i / kInGroup * kGroup;
      const std::size_t inGroup = i % kInGroup;
      if (inGroup == 0) {
        const std::size_t pair = g[0] >> 4 & 7;
        scale = 1 << (g[0] & 15);
        first = Signed16(coefficients + 4 * pair);
        second = Signed16(coefficients + 4 * pair + 2);
      }
      const int byte = g[1 + inGroup / 2];
      const int bits = inGroup % 2 == 0 ? byte >> 4 : byte & 15;
      const std::int64_t sum = static_cast<std::int64_t>(bits < 8 ? bits : bits - 16) * scale * 2048 + 1024 +
                               static_cast<std::int64_t>(first) * last + static_cast<std::int64_t>(second) * beforeLast;
      const int sample = static_cast<int>(std::clamp<std::int64_t>(sum >> 11, -32768, 32767));
      beforeLast = last;
      last = sample;
      samples[start + 2 * i + channel] = static_cast<std::int16_t>(sample);
      if (channels == 1)
        samples[start + 2 * i + 1] = static_cast<std::int16_t>(sample);
    }
  }
  return true;
}

} // namespace vexxed

// The sounds of the other consoles: see sound.hpp
#include "sound.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <string_view>

namespace vexxed {
namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr std::size_t kMostChannels = 16;
constexpr std::uint32_t kFastest = 192000; // samples a second

std::uint32_t Little16(const std::uint8_t* p) { return p[0] | std::uint32_t{p[1]} << 8; }
std::uint32_t Little32(const std::uint8_t* p) { return Little16(p) | Little16(p + 2) << 16; }
std::uint32_t Large32(const std::uint8_t* p) { return std::uint32_t{p[0]} << 24 | std::uint32_t{p[1]} << 16 | std::uint32_t{p[2]} << 8 | p[3]; }
std::int16_t Limit(int value) { return static_cast<std::int16_t>(std::clamp(value, -32768, 32767)); }
bool Begins(const Bytes& file, std::size_t at, std::string_view mark) {
  return at <= file.size() && mark.size() <= file.size() - at && std::equal(mark.begin(), mark.end(), file.begin() + static_cast<std::ptrdiff_t>(at));
}

} // namespace

std::optional<Sound> Sound::ParseXbox(const Bytes& file, std::string& error) {
  constexpr std::uint32_t kXboxCoding = 0x69;
  constexpr std::size_t kBlock = 36, kBlockSamples = 64;
  static constexpr std::array<int, 89> kSteps = {
      7,    8,    9,    10,   11,   12,   13,   14,   16,   17,   19,   21,   23,   25,   28,    31,    34,    37,    41,    45,    50,    55,    60,
      66,   73,   80,   88,   97,   107,  118,  130,  143,  157,  173,  190,  209,  230,  253,   279,   307,   337,   371,   408,   449,   494,   544,
      598,  658,  724,  796,  876,  963,  1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,
      5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
  static constexpr std::array<int, 8> kStepChange = {-1, -1, -1, -1, 2, 4, 6, 8};
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  if (!Begins(file, 0, "RIFF") || !Begins(file, 8, "WAVE"))
    return fail("this is not a sound of the Xbox");
  Sound sound;
  sound.channels = 0;
  const std::uint8_t* data = nullptr;
  std::size_t size = 0;
  for (std::size_t at = 12; file.size() - at >= 8 && at < file.size();) {
    const std::size_t length = Little32(&file[at + 4]);
    if (length > file.size() - at - 8)
      return fail("the sound is shorter than it says");
    const std::uint8_t* const contents = file.data() + at + 8;
    if (Begins(file, at, "fmt ") && length >= 16) {
      if (Little16(contents) != kXboxCoding)
        return fail("the coding of the sound is unknown");
      sound.channels = Little16(contents + 2);
      sound.rate = Little32(contents + 4);
    } else if (Begins(file, at, "data")) {
      data = contents;
      size = length;
    }
    at += std::min(8 + length + length % 2, file.size() - at);
  }
  if (sound.channels == 0 || sound.channels > kMostChannels || sound.rate == 0 || sound.rate > kFastest || data == nullptr)
    return fail("the sound has impossible values");
  const std::size_t blocks = size / (kBlock * sound.channels);
  sound.samples.resize(blocks * kBlockSamples * sound.channels);
  for (std::size_t block = 0; block < blocks; ++block) {
    const std::uint8_t* const start = data + block * kBlock * sound.channels;
    for (std::size_t channel = 0; channel < sound.channels; ++channel) {
      int sample = static_cast<std::int16_t>(Little16(start + channel * 4));
      int step = std::min<int>(start[channel * 4 + 2], static_cast<int>(kSteps.size()) - 1);
      for (std::size_t i = 0; i < kBlockSamples; ++i) {
        // The sample of the head is the first one, so the last difference is not used.
        sound.samples[(block * kBlockSamples + i) * sound.channels + channel] = static_cast<std::int16_t>(sample);
        // After the heads, the channels take turns with 4 bytes each.
        const std::uint8_t both = start[(4 + i / 8 * 4) * sound.channels + channel * 4 + i % 8 / 2];
        const int bits = both >> i % 2 * 4 & 15, size4 = kSteps[static_cast<std::size_t>(step)];
        const int change = size4 / 8 + (bits & 4 ? size4 : 0) + (bits & 2 ? size4 / 2 : 0) + (bits & 1 ? size4 / 4 : 0);
        sample = Limit(bits & 8 ? sample - change : sample + change);
        step = std::clamp(step + kStepChange[static_cast<std::size_t>(bits & 7)], 0, static_cast<int>(kSteps.size()) - 1);
      }
    }
  }
  return sound;
}

std::optional<Sound> Sound::ParsePlayStation2(const Bytes& file, std::string& error) {
  constexpr std::size_t kHead = 48, kBlock = 16, kBlockSamples = 28;
  constexpr int kLastFlag = 7; // this block, and all after it, are not played
  static constexpr std::array<std::array<int, 2>, 5> kFilters = {{{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}}}; // 64 is 1
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  Sound sound;
  std::size_t start = 0, part = 0; // `part`: how many bytes of one channel there are before the next one
  if (Begins(file, 0, "AAAp") && file.size() >= 8) {
    part = Little16(&file[4]);
    sound.channels = Little16(&file[6]);
    start = 8;
    if (sound.channels == 0 || sound.channels > kMostChannels || part == 0 || part % kBlock != 0)
      return fail("the sound has impossible channels");
  }
  const std::size_t data = start + sound.channels * kHead;
  if (!Begins(file, start, "VAGp") || file.size() < data)
    return fail("this is not a sound of the PlayStation 2");
  sound.rate = Large32(&file[start + 16]);
  if (sound.rate == 0 || sound.rate > kFastest)
    return fail("the sound has an impossible speed");
  std::size_t blocks = std::min<std::size_t>(Large32(&file[start + 12]), (file.size() - data) / sound.channels) / kBlock;
  if (sound.channels == 1)
    part = std::max(blocks, std::size_t{1}) * kBlock;
  const auto placeOf = [&](std::size_t channel, std::size_t block) {
    const std::size_t byte = block * kBlock;
    return data + byte / part * part * sound.channels + channel * part + byte % part;
  };
  while (blocks > 0 && placeOf(sound.channels - 1, blocks - 1) + kBlock > file.size())
    --blocks;
  for (std::size_t block = 0; block < blocks; ++block)
    if (file[placeOf(0, block) + 1] == kLastFlag)
      blocks = block;
  sound.samples.resize(blocks * kBlockSamples * sound.channels);
  for (std::size_t channel = 0; channel < sound.channels; ++channel) {
    int last = 0, beforeLast = 0;
    for (std::size_t block = 0; block < blocks; ++block) {
      const std::uint8_t* const from = &file[placeOf(channel, block)];
      const auto& filter = kFilters[std::min<std::size_t>(from[0] >> 4, kFilters.size() - 1)];
      const int shift = std::min(from[0] & 15, 12);
      for (std::size_t i = 0; i < kBlockSamples; ++i) {
        const int bits = from[2 + i / 2] >> i % 2 * 4 & 15;
        const int difference = (bits >= 8 ? bits - 16 : bits) * 4096 >> shift;
        const int sample = Limit(difference + ((last * filter[0] + beforeLast * filter[1] + 32) >> 6));
        beforeLast = last;
        last = sample;
        sound.samples[(block * kBlockSamples + i) * sound.channels + channel] = static_cast<std::int16_t>(sample);
      }
    }
  }
  return sound;
}

} // namespace vexxed

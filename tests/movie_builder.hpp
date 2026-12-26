// Makes small movies and their pictures for the tests.
#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <functional>
#include <numbers>
#include <vector>

using Bytes = std::vector<std::uint8_t>;

inline void Put16(Bytes& out, std::uint32_t value) {
  out.push_back(static_cast<std::uint8_t>(value >> 8));
  out.push_back(static_cast<std::uint8_t>(value));
}
inline void Put32(Bytes& out, std::uint32_t value) {
  Put16(out, value >> 16);
  Put16(out, value & 0xFFFF);
}
inline void Append(Bytes& out, const Bytes& more) { out.insert(out.end(), more.begin(), more.end()); }

struct PictureOptions {
  int width = 32, height = 32;
  bool startsAnew = false; // after each row
  int codeLength = 8;      // of all codes; 8 or more
  std::uint8_t step = 1;   // of all numbers
};

// `color`: brightness and both colors of a pixel, from 0 to 255
inline Bytes MakePicture(const PictureOptions& options, const std::function<std::array<double, 3>(int x, int y)>& color) {
  Bytes out{0xFF, 0xD8, 0xFF, 0xDB};
  Put16(out, 2 + 65);
  out.push_back(0);
  out.insert(out.end(), 64, options.step);
  Append(out, {0xFF, 0xC0});
  Put16(out, 17);
  out.push_back(8);
  Put16(out, static_cast<std::uint32_t>(options.height));
  Put16(out, static_cast<std::uint32_t>(options.width));
  Append(out, {3, 1, 0x22, 0, 2, 0x11, 0, 3, 0x11, 0});
  if (options.startsAnew) {
    Append(out, {0xFF, 0xDD, 0, 4});
    Put16(out, static_cast<std::uint32_t>(options.width / 16));
  }
  // One code for each byte from 0 to 11 and to 250. All have the same length, so the code is the value itself.
  constexpr int kFirst = 12, kOthers = 251;
  for (const bool isOther : {false, true}) {
    const int count = isOther ? kOthers : kFirst;
    Append(out, {0xFF, 0xC4});
    Put16(out, static_cast<std::uint32_t>(2 + 17 + count));
    out.push_back(isOther ? 0x10 : 0);
    for (int length = 1; length <= 16; ++length)
      out.push_back(static_cast<std::uint8_t>(length == options.codeLength ? count : 0));
    for (int i = 0; i < count; ++i)
      out.push_back(static_cast<std::uint8_t>(i));
  }
  Append(out, {0xFF, 0xDA, 0, 12, 3, 1, 0, 2, 0, 3, 0, 0, 63, 0});

  std::uint32_t bits = 0;
  int waiting = 0;
  const auto put = [&](int value, int length) {
    for (int i = length - 1; i >= 0; --i) {
      bits = bits << 1 | (value >> i & 1);
      if (++waiting == 8) {
        out.push_back(static_cast<std::uint8_t>(bits));
        waiting = 0;
      }
    }
  };
  const auto finishByte = [&] {
    while (waiting != 0)
      put(1, 1);
  };
  const auto putNumber = [&](int zeros, int number) {
    const int length = static_cast<int>(std::bit_width(static_cast<unsigned>(std::abs(number))));
    put(zeros << 4 | length, options.codeLength);
    put(number < 0 ? number + (1 << length) - 1 : number, length);
  };
  std::array<int, 64> zigzag{};
  for (int line = 0, next = 0; line < 15; ++line)
    for (int i = 0; i <= line; ++i)
      if (const int row = line % 2 != 0 ? i : line - i; row < 8 && line - row < 8)
        zigzag[static_cast<std::size_t>(next++)] = row * 8 + line - row;
  std::array<int, 3> before{};
  const auto putBlock = [&](std::size_t part, const std::function<double(int, int)>& pixel) {
    std::array<int, 64> numbers;
    for (int row = 0; row < 8; ++row)
      for (int column = 0; column < 8; ++column) {
        double sum = 0;
        for (int y = 0; y < 8; ++y)
          for (int x = 0; x < 8; ++x)
            sum += (pixel(x, y) - 128) * std::cos((2 * x + 1) * column * std::numbers::pi / 16) * std::cos((2 * y + 1) * row * std::numbers::pi / 16);
        const double scale = (row == 0 ? std::numbers::sqrt2 / 2 : 1) * (column == 0 ? std::numbers::sqrt2 / 2 : 1) / 4;
        numbers[static_cast<std::size_t>(row * 8 + column)] = static_cast<int>(std::lround(sum * scale / options.step));
      }
    putNumber(0, numbers[0] - before[part]);
    before[part] = numbers[0];
    int zeros = 0;
    for (std::size_t i = 1; i < 64; ++i) {
      const int number = numbers[static_cast<std::size_t>(zigzag[i])];
      if (number == 0) {
        ++zeros;
        continue;
      }
      for (; zeros > 15; zeros -= 16)
        put(0xF0, options.codeLength);
      putNumber(zeros, number);
      zeros = 0;
    }
    if (zeros != 0)
      put(0, options.codeLength);
  };
  for (int top = 0; top < options.height; top += 16) {
    if (options.startsAnew && top != 0) {
      finishByte();
      before = {};
    }
    for (int left = 0; left < options.width; left += 16) {
      for (int i = 0; i < 4; ++i)
        putBlock(0, [&](int x, int y) { return color(left + i % 2 * 8 + x, top + i / 2 * 8 + y)[0]; });
      for (std::size_t part = 1; part < 3; ++part)
        putBlock(part, [&](int x, int y) { return color(left + 2 * x, top + 2 * y)[part]; });
    }
  }
  finishByte();
  Append(out, {0xFF, 0xD9});
  return out;
}

// The sound of one track: every sample is `levels[channel]`, if it is a multiple of 256 up to 7 times that.
inline Bytes MakeMovieSound(const std::vector<int>& levels, std::uint32_t samples) {
  const std::uint32_t groups = (samples + 13) / 14;
  Bytes out;
  Put32(out, groups * 8);
  Put32(out, samples);
  out.resize(80); // no memory of the samples before
  for (const int level : levels)
    for (std::uint32_t i = 0; i < groups; ++i) {
      out.push_back(8); // times 256
      out.insert(out.end(), 7, static_cast<std::uint8_t>((level / 256 & 15) * 17));
    }
  return out;
}

struct MovieOptions {
  int width = 32, height = 32;
  float picturesPerSecond = 25;
  std::uint32_t channels = 2, rate = 32000, tracks = 1; // 0 tracks: no sound
  std::uint32_t samples = 1280;                         // with each picture
};

inline Bytes MakeMovie(const MovieOptions& options, const std::vector<Bytes>& pictures, const std::vector<Bytes>& soundOfTracks) {
  std::vector<Bytes> parts;
  for (const Bytes& picture : pictures) {
    Bytes part(8);
    Put32(part, static_cast<std::uint32_t>(picture.size()));
    if (options.tracks != 0)
      Put32(part, static_cast<std::uint32_t>(soundOfTracks[0].size()));
    Append(part, picture);
    for (std::uint32_t i = 0; i < options.tracks; ++i)
      Append(part, soundOfTracks[i]);
    part.resize((part.size() + 31) / 32 * 32);
    parts.push_back(part);
  }
  const auto set = [](Bytes& out, std::size_t at, std::size_t value) {
    for (std::size_t i = 0; i < 4; ++i)
      out[at + i] = static_cast<std::uint8_t>(value >> (24 - 8 * i));
  };
  std::size_t largest = 0, all = 0;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    set(parts[i], 0, parts[(i + 1) % parts.size()].size());
    set(parts[i], 4, parts[(i + parts.size() - 1) % parts.size()].size());
    largest = std::max(largest, parts[i].size());
    all += parts[i].size();
  }
  Bytes out{'T', 'H', 'P', 0};
  const auto number = [&](std::size_t value) { Put32(out, static_cast<std::uint32_t>(value)); };
  number(0x11000);
  number(largest);
  number(options.samples);
  number(std::bit_cast<std::uint32_t>(options.picturesPerSecond));
  number(parts.size());
  number(parts[0].size());
  number(all);
  number(0x30);
  number(0);
  number(0x60);
  number(0x60 + all - parts.back().size());
  number(options.tracks != 0 ? 2 : 1);
  out.push_back(0);
  out.push_back(options.tracks != 0 ? 1 : 0xFF);
  out.resize(out.size() + 14, 0xFF);
  number(static_cast<std::size_t>(options.width));
  number(static_cast<std::size_t>(options.height));
  number(0);
  if (options.tracks != 0) {
    number(options.channels);
    number(options.rate);
    number(options.samples * parts.size());
    number(options.tracks);
  }
  out.resize(0x60);
  for (const Bytes& part : parts)
    Append(out, part);
  return out;
}

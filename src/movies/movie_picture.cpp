#include "movie_picture.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace vexxed {
namespace {

// Where each number of a block belongs: they are stored in a zigzag, from the coarse to the fine details.
constexpr std::array<std::uint8_t, 64> MakeZigzag() {
  std::array<std::uint8_t, 64> places{};
  std::size_t next = 0;
  for (int line = 0; line < 15; ++line) { // from the lower left to the upper right, and back
    for (int i = 0; i <= line; ++i) {
      const int row = line % 2 != 0 ? i : line - i, column = line - row;
      if (row < 8 && column < 8)
        places[next++] = static_cast<std::uint8_t>(row * 8 + column);
    }
  }
  return places;
}
constexpr auto kZigzag = MakeZigzag();
static_assert(kZigzag[1] == 1 && kZigzag[2] == 8 && kZigzag[3] == 16 && kZigzag[62] == 62 && kZigzag[63] == 63);

std::size_t Big16(const std::uint8_t* p) { return static_cast<std::size_t>(p[0]) << 8 | p[1]; }

std::uint8_t ToByte(float value) { return static_cast<std::uint8_t>(std::clamp(static_cast<int>(value + 0.5f), 0, 255)); }

// One line of eight numbers: waves to pixels. The even waves are the same on both halves, the odd ones change the sign.
void TransformLine(float* p, std::ptrdiff_t step) {
  static const std::array<float, 8> c = [] { // cosines of a wave; the first one for the constant part
    std::array<float, 8> values{};
    for (std::size_t i = 0; i < 8; ++i)
      values[i] = static_cast<float>(i == 0 ? std::sqrt(0.125) : 0.5 * std::cos(static_cast<double>(i) * std::numbers::pi / 16));
    return values;
  }();
  const float x1 = p[step], x2 = p[2 * step], x3 = p[3 * step], x5 = p[5 * step], x6 = p[6 * step], x7 = p[7 * step];
  const float sum = (p[0] + p[4 * step]) * c[0], difference = (p[0] - p[4 * step]) * c[0];
  const float outer = c[2] * x2 + c[6] * x6, inner = c[6] * x2 - c[2] * x6;
  const float even[4] = {sum + outer, difference + inner, difference - inner, sum - outer};
  const float odd[4] = {c[1] * x1 + c[3] * x3 + c[5] * x5 + c[7] * x7, c[3] * x1 - c[7] * x3 - c[1] * x5 - c[5] * x7,
                        c[5] * x1 - c[1] * x3 + c[7] * x5 + c[3] * x7, c[7] * x1 - c[5] * x3 + c[3] * x5 - c[1] * x7};
  for (std::ptrdiff_t i = 0; i < 4; ++i) {
    p[i * step] = even[i] + odd[i];
    p[(7 - i) * step] = even[i] - odd[i];
  }
}

} // namespace

// Reads the coded pixels bit by bit. After the end come zeros, and HasEnded tells it.
class MoviePictureDecoder::Bits {
public:
  Bits(const std::uint8_t* data, const std::uint8_t* end) : m_next(data), m_end(end) {}

  // The next bits, without going on. At most 16.
  std::uint32_t Look(int count) {
    while (m_count < 16) {
      m_bits = m_bits << 8 | (m_next != m_end ? *m_next : 0u);
      if (m_next != m_end)
        ++m_next;
      else
        m_missing += 8;
      m_count += 8;
    }
    return static_cast<std::uint32_t>(m_bits >> (m_count - count)) & ((1u << count) - 1);
  }
  void Skip(int count) { m_count -= count; } // not more than the last Look
  // A number of this many bits. Those that start with 0 are the negative ones.
  int Number(int count) {
    if (count == 0)
      return 0;
    const int value = static_cast<int>(Look(count));
    Skip(count);
    return value < 1 << (count - 1) ? value - (1 << count) + 1 : value;
  }
  void SkipRestOfByte() { Skip(m_count % 8); }
  bool HasEnded() const { return m_missing > m_count; } // bits were used that do not exist

private:
  const std::uint8_t* m_next;
  const std::uint8_t* m_end;
  std::uint64_t m_bits = 0;
  int m_count = 0;
  long m_missing = 0;
};

bool MoviePictureDecoder::ReadCode(const std::uint8_t* data, std::size_t size, std::size_t& used, Code& code) {
  constexpr std::size_t kLengths = 16;
  if (size < kLengths)
    return false;
  std::size_t count = 0;
  for (std::size_t i = 0; i < kLengths; ++i)
    count += data[i];
  if (count > 256 || count > size - kLengths)
    return false;
  used = kLengths + count;
  code = {};
  code.values.assign(data + kLengths, data + used);
  std::int32_t next = 0;    // the codes of a length follow each other
  std::int32_t place = 0;   // in `values`
  for (int length = 1; length <= 16; ++length) {
    const std::int32_t here = data[length - 1];
    code.offsets[static_cast<std::size_t>(length)] = place - next;
    if (next + here > 1 << length)
      return false; // more codes than there can be
    for (std::int32_t i = 0; i < here && length <= Code::kQuickBits; ++i) {
      const int rest = Code::kQuickBits - length;
      const Code::Quick quick{static_cast<std::uint8_t>(length), code.values[static_cast<std::size_t>(place + i)]};
      std::fill_n(code.quick.begin() + ((next + i) << rest), 1 << rest, quick);
    }
    next += here;
    place += here;
    code.ends[static_cast<std::size_t>(length)] = next << (16 - length);
    next <<= 1;
  }
  code.isKnown = true;
  return true;
}

int MoviePictureDecoder::ReadValue(Bits& bits, const Code& code) {
  const auto next = static_cast<std::int32_t>(bits.Look(16));
  const Code::Quick quick = code.quick[static_cast<std::size_t>(next >> (16 - Code::kQuickBits))];
  if (quick.length != 0) {
    bits.Skip(quick.length);
    return quick.value;
  }
  for (int length = Code::kQuickBits + 1; length <= 16; ++length) {
    if (next < code.ends[static_cast<std::size_t>(length)]) {
      bits.Skip(length);
      return code.values[static_cast<std::size_t>((next >> (16 - length)) + code.offsets[static_cast<std::size_t>(length)])];
    }
  }
  return -1;
}

// `before`: the first number of the last block of this kind, because only the difference is stored.
// `last`: the place of the last number in the zigzag that is not 0
bool MoviePictureDecoder::ReadBlock(Bits& bits, const Code& first, const Code& others, const Block& steps, int& before, Block& block,
                                    int& last) {
  constexpr int kMostFirst = 11, kMostOthers = 10; // bits of a number, for pictures of 8 bits
  block.fill(0);
  last = 0;
  const int size = ReadValue(bits, first);
  if (size < 0 || size > kMostFirst)
    return false;
  before = std::clamp(before + bits.Number(size), -32768, 32767);
  block[0] = static_cast<float>(before) * steps[0];
  for (int i = 1; i < 64; ++i) {
    const int value = ReadValue(bits, others);
    if (value < 0)
      return false;
    const int zeros = value >> 4, count = value & 15;
    if (count == 0) {
      if (zeros != 15)
        break; // the rest is 0
      i += 15;
      continue;
    }
    i += zeros;
    if (i > 63 || count > kMostOthers)
      return false;
    const std::size_t place = kZigzag[static_cast<std::size_t>(i)];
    block[place] = static_cast<float>(bits.Number(count)) * steps[place];
    last = i;
  }
  return !bits.HasEnded();
}

void MoviePictureDecoder::Transform(Block& block, int last) {
  if (last == 0) { // one color
    block.fill(block[0] / 8);
    return;
  }
  // The first ten numbers of the zigzag are in the first four rows.
  const std::size_t rows = last < 10 ? 4 : 8;
  for (std::size_t row = 0; row < rows; ++row)
    TransformLine(block.data() + 8 * row, 1);
  for (std::size_t column = 0; column < 8; ++column)
    TransformLine(block.data() + column, 8);
}

bool MoviePictureDecoder::Decode(const std::uint8_t* data, std::size_t size, std::uint16_t width, std::uint16_t height, Texture& out,
                                 std::string& error) {
  const auto fail = [&](const char* message) {
    error = message;
    return false;
  };
  if (width == 0 || height == 0 || width % 16 != 0 || height % 16 != 0)
    return fail("the size of the picture is not a multiple of 16");
  if (size < 4 || data[0] != 0xFF || data[1] != 0xD8)
    return fail("the picture does not start like a JPEG picture");

  struct Part { // brightness and the two colors
    std::uint8_t name, steps, first, others;
    int before;
  };
  std::array<Part, 3> parts{};
  m_hasSteps.fill(false); // each picture has its own
  for (Code* const code : {&m_first[0], &m_first[1], &m_others[0], &m_others[1]})
    code->isKnown = false;
  bool hasSize = false, hasPixels = false;
  std::size_t partsToStart = 0; // 0: only once
  std::size_t at = 2;
  while (!hasPixels) {
    if (size - at < 4 || data[at] != 0xFF)
      return fail("the header of the picture is damaged");
    const std::uint8_t kind = data[at + 1];
    if (kind == 0xFF) { // filling
      ++at;
      continue;
    }
    const std::size_t length = Big16(data + at + 2);
    if (length < 2 || length > size - at - 2)
      return fail("the header of the picture is damaged");
    const std::uint8_t* p = data + at + 4;
    std::size_t left = length - 2;
    at += 2 + length;
    if (kind == 0xDB) { // the steps of the numbers
      while (left != 0) {
        const std::size_t number = p[0];
        if (left < 65 || number >= m_steps.size())
          return fail("the picture has steps of an unknown kind");
        for (std::size_t i = 0; i < 64; ++i)
          m_steps[number][kZigzag[i]] = p[1 + i];
        m_hasSteps[number] = true;
        p += 65;
        left -= 65;
      }
    } else if (kind == 0xC4) { // codes
      while (left != 0) {
        const std::size_t number = p[0] & 15, isOther = p[0] >> 4;
        std::size_t used = 0;
        if (number >= m_first.size() || isOther > 1 || !ReadCode(p + 1, left - 1, used, (isOther != 0 ? m_others : m_first)[number]))
          return fail("the codes of the picture are damaged");
        p += 1 + used;
        left -= 1 + used;
      }
    } else if (kind == 0xC0) { // size
      if (left != 15 || p[0] != 8 || p[5] != 3)
        return fail("the picture has an unknown format");
      if (Big16(p + 1) != height || Big16(p + 3) != width)
        return fail("the picture has another size than the movie");
      for (std::size_t i = 0; i < 3; ++i) {
        const std::uint8_t* const q = p + 6 + 3 * i;
        if (q[1] != (i == 0 ? 0x22 : 0x11) || q[2] >= m_steps.size())
          return fail("the picture has an unknown format");
        parts[i].name = q[0];
        parts[i].steps = q[2];
      }
      hasSize = true;
    } else if (kind == 0xDA) { // the pixels follow
      if (!hasSize || left != 10 || p[0] != 3)
        return fail("the picture has an unknown format");
      for (std::size_t i = 0; i < 3; ++i) {
        parts[i].first = p[2 + 2 * i] >> 4;
        parts[i].others = p[2 + 2 * i] & 15;
        if (p[1 + 2 * i] != parts[i].name || parts[i].first >= m_first.size() || parts[i].others >= m_others.size())
          return fail("the picture has an unknown format");
        if (!m_hasSteps[parts[i].steps] || !m_first[parts[i].first].isKnown || !m_others[parts[i].others].isKnown)
          return fail("the picture has no tables");
      }
      hasPixels = true;
    } else if (kind == 0xDD) { // after so many parts of 16 by 16, the pixels start anew
      if (left != 2)
        return fail("the header of the picture is damaged");
      partsToStart = Big16(p);
    } else if (kind > 0xC0 && kind < 0xD0) {
      return fail("the picture has an unknown format");
    } // everything else is not needed
  }

  // GX wants blocks of 4 by 4 pixels, each with 32 bytes of strength and red, then 32 bytes of green and blue.
  out.format = Texture::Format::RGBA8;
  out.width = width;
  out.height = height;
  out.levels = 1;
  out.pixels.resize(TextureLevelSize(out.format, width, height));
  Bits bits(data + at, data + size);
  std::array<Block, 6> blocks;
  std::size_t done = 0;
  for (std::size_t top = 0; top < height; top += 16) {
    for (std::size_t left = 0; left < width; left += 16, ++done) {
      if (partsToStart != 0 && done != 0 && done % partsToStart == 0) {
        bits.SkipRestOfByte();
        for (Part& part : parts)
          part.before = 0;
      }
      for (std::size_t i = 0; i < blocks.size(); ++i) { // four of brightness, then one of each color
        Part& part = parts[i < 4 ? 0 : i - 3];
        int last = 0;
        if (!ReadBlock(bits, m_first[part.first], m_others[part.others], m_steps[part.steps], part.before, blocks[i], last))
          return fail("the pixels of the picture are damaged");
        Transform(blocks[i], last);
      }
      for (std::size_t y = 0; y < 16; ++y) {
        const float* const bright[] = {blocks[y / 8 * 2].data() + y % 8 * 8, blocks[y / 8 * 2 + 1].data() + y % 8 * 8};
        const float* const blue = blocks[4].data() + y / 2 * 8;
        const float* const red = blocks[5].data() + y / 2 * 8;
        // The usual rules of JPEG files. Like the original, a color counts for its four pixels without a soft change.
        std::array<float, 16> reds, greens, blues;
        for (std::size_t x = 0; x < 16; ++x) {
          const float base = bright[x / 8][x % 8] + 128;
          reds[x] = base + 1.402f * red[x / 2];
          greens[x] = base - 0.344136f * blue[x / 2] - 0.714136f * red[x / 2];
          blues[x] = base + 1.772f * blue[x / 2];
        }
        std::uint8_t* line = out.pixels.data() + ((top + y) / 4 * (width / 4) + left / 4) * 64 + (top + y) % 4 * 8;
        for (std::size_t x = 0; x < 16; x += 4, line += 64) {
          for (std::size_t i = 0; i < 4; ++i) {
            line[2 * i] = 255;
            line[2 * i + 1] = ToByte(reds[x + i]);
            line[2 * i + 32] = ToByte(greens[x + i]);
            line[2 * i + 33] = ToByte(blues[x + i]);
          }
        }
      }
    }
  }
  bits.SkipRestOfByte();
  if (bits.Look(16) != 0xFFD9 || bits.HasEnded())
    return fail("the picture does not end where it should");
  return true;
}

} // namespace vexxed

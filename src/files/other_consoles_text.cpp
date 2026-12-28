// The compiled texts of the other consoles: see compiled_text.hpp.
#include "other_consoles.hpp"

#include "other_consoles_parts.hpp"

#include <algorithm>
#include <array>

namespace vexxed::other {
namespace {

// Some links are only for some consoles, with a bit for each: 2 Xbox, 4 GameCube, 8 PlayStation 2; 0 is for all. Gives the console
// of this disc the bit of the GameCube, so that its own links work. In events all bits are one place further, and 1 means: never.
std::uint32_t TurnConsoles(std::uint32_t bits, Console console, bool isEvent) {
  constexpr std::uint32_t kXbox = 2, kGameCube = 4, kPlayStation2 = 8;
  const int shift = isEvent ? 1 : 0;
  const std::uint32_t never = isEvent ? bits & 1 : 0;
  if (bits == 0)
    return 0;
  const std::uint32_t own = (console == Console::Xbox ? kXbox : kPlayStation2) << shift;
  // Another bit stands for: not here
  return never | (((bits & own) != 0 ? kGameCube : kXbox) << shift);
}

// Whether the part `inner` of `outer` says for which consoles it is
bool HasConsoles(std::string_view outer, std::string_view inner) {
  const auto is = [](std::string_view name, std::string_view wanted) {
    return std::equal(name.begin(), name.end(), wanted.begin(), wanted.end(), [](char a, char b) { return (a >= 'A' && a <= 'Z' ? a - 'A' + 'a' : a) == b; });
  };
  return (is(outer, "cause") && is(inner, "cp")) || (is(outer, "event") && is(inner, "ef"));
}

// How somebody moves in a scene: see ReadMoments in performance.cpp. Only the numbers with 4 bytes are different.
Bytes TurnMoments(View stream) {
  constexpr std::uint8_t kHasMore = 1, kKind = 0xC0, kChanges = 0, kValues = 0x40, kMode = 0x40;
  Bytes out;
  std::size_t at = 0;
  while (at < stream.size()) {
    const std::uint8_t first = stream[at], second = (first & kHasMore) != 0 ? Cut(stream, at + 1, 1)[0] : std::uint8_t{0};
    const std::size_t head = (first & kHasMore) != 0 ? 2 : 1;
    if ((first & kKind) != kChanges && (first & kKind) != kValues)
      break;
    Put(out, Cut(stream, at, head));
    at += head;
    const std::size_t width = (first & kKind) == kValues ? 4 : 1;
    for (int i = 0; i < 6; ++i) {
      if (i < 5 ? (first & (32 >> i)) == 0 : (second & 128) == 0)
        continue;
      Put(out, Turn(Cut(stream, at, width), width));
      at += width;
    }
    if ((second & kMode) != 0)
      Put(out, Cut(stream, at++, 1));
  }
  Put(out, stream.subspan(at));
  return out;
}

} // namespace

void TurnText(View data, Bytes& out, Console console, std::string_view outer, int level) {
  Check(level < 32, "the compiled text file is damaged");
  for (std::size_t at = 0; at < data.size();) {
    const std::uint8_t head = Cut(data, at, 2)[0];
    Put(out, data.subspan(at, 2));
    at += 2;
    const std::size_t sizeBytes = std::array<std::size_t, 4>{0, 1, 2, 4}[head >> 6];
    std::size_t size = 0;
    for (std::size_t i = 0; i < sizeBytes; ++i)
      size |= std::size_t{Cut(data, at + i, 1)[0]} << 8 * i;
    Put(out, Turn(Cut(data, at, sizeBytes), std::max<std::size_t>(sizeBytes, 1)));
    at += sizeBytes;
    if (head & 0x20) {
      Put(out, Turn(Cut(data, at, 2), 2));
      at += 2;
    }
    const std::size_t name = std::size_t{Cut(data, at, 1)[0]} + 2;
    Put(out, Cut(data, at, name));
    const std::string_view word(reinterpret_cast<const char*>(data.data() + at + 1), name - 2);
    at += name;
    const View contents = Cut(data, at, size);
    at += size;
    const int type = head & 0x1F;
    if (type >= 4 && type <= 9 && (size == 1 || size == 2 || size == 4) && HasConsoles(outer, word)) {
      std::uint32_t bits = 0;
      for (std::size_t i = 0; i < size; ++i)
        bits |= std::uint32_t{contents[i]} << 8 * i;
      bits = TurnConsoles(bits, console, word.front() == 'e' || word.front() == 'E');
      for (std::size_t i = size; i-- > 0;)
        out.push_back(static_cast<std::uint8_t>(bits >> 8 * i));
      continue;
    }
    switch (type) {
    case 3:
      Put(out, outer == "PERFORMANCE" && word == "STREAM" ? TurnMoments(contents) : Bytes(contents.begin(), contents.end()));
      break;
    case 1:
      TurnText(contents, out, console, word, level + 1);
      break;
    case 2: {
      const std::size_t text = std::size_t{Cut(contents, 0, 1)[0]} + 2;
      Put(out, Cut(contents, 0, text));
      TurnText(contents.subspan(text), out, console, word, level + 1);
      break;
    }
    case 6:
    case 9:
      Put(out, Turn(contents, 2));
      break;
    case 7:
    case 10:
      Put(out, Turn(contents, 4));
      break;
    case 12: // texts, each with its length in two bytes in front and a 0 behind
      for (std::size_t next = 0; next < contents.size();) {
        const View length = Cut(contents, next, 2);
        const std::size_t text = (std::size_t{length[1]} << 8 | length[0]) + 1;
        Put(out, Turn(length, 2));
        Put(out, Cut(contents, next + 2, text));
        next += 2 + text;
      }
      break;
    default:
      Put(out, contents);
    }
  }
}

} // namespace vexxed::other

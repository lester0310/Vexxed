#include "compiled_text.hpp"

#include "part_file.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace vexxed {
namespace {

constexpr int kMostLevels = 32; // far more than any file has, and safe for the stack

bool ReadParts(const std::uint8_t* at, const std::uint8_t* end, int level, std::vector<TextPart>& out) {
  const auto has = [&](std::size_t count) { return count <= static_cast<std::size_t>(end - at); };
  // Texts have their length in front and a 0 behind.
  const auto readText = [&](std::string& text) {
    if (!has(1) || !has(std::size_t{at[0]} + 2))
      return false;
    text.assign(at + 1, at + 1 + at[0]);
    at += std::size_t{at[0]} + 2;
    return true;
  };
  if (level > kMostLevels)
    return false;
  while (at != end) {
    if (!has(2))
      return false;
    const std::uint8_t head = at[0];
    at += 2;
    std::size_t size = 0;
    const std::size_t sizeBytes = std::array<std::size_t, 4>{0, 1, 2, 4}[head >> 6];
    if (!has(sizeBytes))
      return false;
    for (std::size_t i = 0; i < sizeBytes; ++i)
      size = size << 8 | *at++;
    if (head & 0x20) {
      if (!has(2))
        return false;
      at += 2;
    }
    TextPart part;
    if (!readText(part.name) || !has(size))
      return false;
    std::transform(part.name.begin(), part.name.end(), part.name.begin(),
                   [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    const std::uint8_t* next = at + size;
    const int type = head & 0x1F;
    const auto numbers = [&](std::size_t width, auto&& read) {
      for (; static_cast<std::size_t>(next - at) >= width; at += width)
        part.numbers.push_back(read(at));
    };
    switch (type) {
    case 2: {
      const std::uint8_t* const fileEnd = end;
      end = next;
      if (!readText(part.text))
        return false;
      end = fileEnd;
      [[fallthrough]];
    }
    case 1:
      if (!ReadParts(at, next, level + 1, part.parts))
        return false;
      break;
    case 3: // any bytes
      part.text.assign(at, next);
      break;
    case 4:
    case 5:
      numbers(1, [](const std::uint8_t* p) { return static_cast<std::int8_t>(p[0]); });
      break;
    case 6:
      numbers(2, [](const std::uint8_t* p) { return static_cast<std::int16_t>(Big16(p)); });
      break;
    case 7:
      numbers(4, [](const std::uint8_t* p) { return static_cast<std::int32_t>(Big32(p)); });
      break;
    case 8:
      numbers(1, [](const std::uint8_t* p) { return p[0]; });
      break;
    case 9:
      numbers(2, [](const std::uint8_t* p) { return Big16(p); });
      break;
    case 10:
      numbers(4, [](const std::uint8_t* p) { return BigFloat(p); });
      break;
    case 11:
      part.text.assign(at, std::find(at, next, 0));
      break;
    case 12: // each text has its length in front, in two bytes, and a 0 behind
      while (at != next) {
        if (next - at < 3 || next - at < 3 + Big16(at))
          return false;
        part.texts.emplace_back(at + 2, at + 2 + Big16(at));
        at += 3 + Big16(at);
      }
      break;
    default:
      break;
    }
    at = next;
    out.push_back(std::move(part));
  }
  return true;
}

} // namespace

const TextPart* TextPart::Find(const char* wanted) const {
  const auto found = std::find_if(parts.begin(), parts.end(), [&](const TextPart& part) { return part.name == wanted; });
  return found == parts.end() ? nullptr : &*found;
}

std::optional<std::vector<TextPart>> ParseCompiledText(const std::vector<std::uint8_t>& file, std::string& error) {
  std::vector<TextPart> parts;
  if (file.size() < 4 || file[0] != 1) {
    error = "this is not a compiled text file";
    return std::nullopt;
  }
  if (!ReadParts(file.data() + 4, file.data() + file.size(), 0, parts)) {
    error = "the compiled text file is damaged";
    return std::nullopt;
  }
  return parts;
}

} // namespace vexxed

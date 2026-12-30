#include "text_document.hpp"

#include "links.hpp" // SameName
#include "part_file.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace vexxed {
namespace {

constexpr int kMostLevels = 32; // the same as in compiled_text.cpp
constexpr std::uint8_t kHasCount = 0x20;
constexpr std::size_t kSizeBytes[] = {0, 1, 2, 4};

using Bytes = std::vector<std::uint8_t>;

bool ReadNodes(const std::uint8_t* at, const std::uint8_t* end, int level, std::vector<TextNode>& out) {
  if (level > kMostLevels)
    return false;
  const auto has = [&](std::size_t count) { return count <= static_cast<std::size_t>(end - at); };
  while (at != end) {
    if (!has(2))
      return false;
    TextNode node;
    node.head = at[0];
    node.depth = at[1];
    at += 2;
    const std::size_t sizeBytes = kSizeBytes[node.head >> 6];
    if (!has(sizeBytes))
      return false;
    std::size_t size = 0;
    for (std::size_t i = 0; i < sizeBytes; ++i)
      size = size << 8 | *at++;
    if (node.head & kHasCount) {
      if (!has(2))
        return false;
      node.count = static_cast<std::uint16_t>(Big16(at));
      at += 2;
    }
    if (!has(1) || !has(std::size_t{at[0]} + 2) || at[at[0] + 1] != 0)
      return false;
    node.name.assign(at + 1, at + 1 + at[0]);
    at += std::size_t{at[0]} + 2;
    if (!has(size))
      return false;
    const std::uint8_t* const next = at + size;
    if (node.Kind() == TextNode::kNamedGroup) {
      if (size < 2 || size < std::size_t{at[0]} + 2 || at[at[0] + 1] != 0)
        return false;
      node.text.assign(at + 1, at + 1 + at[0]);
      at += std::size_t{at[0]} + 2;
    }
    if (!node.IsGroup())
      node.bytes.assign(at, next);
    else if (!ReadNodes(at, next, level + 1, node.parts))
      return false;
    at = next;
    out.push_back(std::move(node));
  }
  return true;
}

void AddText(Bytes& out, std::string_view text) {
  text = text.substr(0, 255);
  out.push_back(static_cast<std::uint8_t>(text.size()));
  out.insert(out.end(), text.begin(), text.end());
  out.push_back(0);
}

void AddBig(Bytes& out, std::uint64_t number, std::size_t bytes) {
  while (bytes-- > 0)
    out.push_back(static_cast<std::uint8_t>(number >> (8 * bytes)));
}

void WriteNode(const TextNode& node, Bytes& out) {
  Bytes contents;
  if (node.Kind() == TextNode::kNamedGroup)
    AddText(contents, node.text);
  for (const TextNode& part : node.parts)
    WriteNode(part, contents);
  contents.insert(contents.end(), node.bytes.begin(), node.bytes.end());
  // Some files use more bytes for a size than it needs, so only one that has become too small changes.
  std::size_t code = node.head >> 6;
  while (code < 3 && contents.size() >> (8 * kSizeBytes[code]) != 0)
    ++code;
  out.push_back(static_cast<std::uint8_t>((node.head & 0x1F) | (node.count ? kHasCount : 0) | code << 6));
  out.push_back(node.depth);
  AddBig(out, contents.size(), kSizeBytes[code]);
  if (node.count)
    AddBig(out, *node.count, 2);
  AddText(out, node.name);
  out.insert(out.end(), contents.begin(), contents.end());
}

// Of each number of this type; 0 if it has none
std::size_t WidthOf(int kind) {
  switch (kind) {
  case 4: case 5: case 8:
    return 1;
  case 6: case 9:
    return 2;
  case 7: case 10:
    return 4;
  default:
    return 0;
  }
}

std::pair<double, double> LimitsOf(int kind) {
  switch (kind) {
  case 4: case 5:
    return {-128, 127};
  case 6:
    return {-32768, 32767};
  case 8:
    return {0, 255};
  case 9:
    return {0, 65535};
  default:
    return {std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()};
  }
}

TextNode Make(int kind, std::string_view name, std::uint8_t depth) {
  TextNode node;
  node.head = static_cast<std::uint8_t>(0x40 | kind);
  node.depth = depth;
  node.name = name;
  return node;
}

} // namespace

const TextNode* TextNode::Find(std::string_view wanted) const {
  const auto found = std::find_if(parts.begin(), parts.end(), [&](const TextNode& part) { return SameName(part.name, wanted); });
  return found == parts.end() ? nullptr : &*found;
}

TextNode* TextNode::Find(std::string_view wanted) { return const_cast<TextNode*>(std::as_const(*this).Find(wanted)); }

std::vector<double> TextNode::Numbers() const {
  std::vector<double> out;
  const int kind = Kind();
  const std::size_t width = WidthOf(kind);
  if (width == 0)
    return out;
  for (std::size_t at = 0; at + width <= bytes.size(); at += width) {
    const std::uint8_t* const from = bytes.data() + at;
    switch (kind) {
    case 4: case 5:
      out.push_back(static_cast<std::int8_t>(from[0]));
      break;
    case 6:
      out.push_back(static_cast<std::int16_t>(Big16(from)));
      break;
    case 7:
      out.push_back(static_cast<std::int32_t>(Big32(from)));
      break;
    case 8:
      out.push_back(from[0]);
      break;
    case 9:
      out.push_back(Big16(from));
      break;
    default:
      out.push_back(BigFloat(from));
    }
  }
  return out;
}

double TextNode::Number(double other) const {
  const auto numbers = Numbers();
  return numbers.empty() ? other : numbers[0];
}

void TextNode::SetNumbers(const std::vector<double>& numbers) {
  int kind = Kind();
  if (WidthOf(kind) == 0)
    return;
  if (kind != kFloat) {
    const auto fits = [&](int type) {
      const auto [low, high] = LimitsOf(type);
      return std::all_of(numbers.begin(), numbers.end(), [&](double n) { return std::round(n) >= low && std::round(n) <= high; });
    };
    for (const int wider : {static_cast<int>(kShort), static_cast<int>(kLong)}) {
      if (!fits(kind))
        kind = wider;
    }
    head = static_cast<std::uint8_t>((head & ~0x1F) | kind);
  }
  bytes.clear();
  for (const double number : numbers) {
    if (kind == kFloat) {
      AddBig(bytes, std::bit_cast<std::uint32_t>(static_cast<float>(number)), 4);
    } else {
      const auto [low, high] = LimitsOf(kind);
      const double whole = std::isfinite(number) ? std::clamp(std::round(number), low, high) : 0;
      AddBig(bytes, static_cast<std::uint64_t>(static_cast<std::int64_t>(whole)), WidthOf(kind));
    }
  }
}

std::string TextNode::Text() const { return {bytes.begin(), std::find(bytes.begin(), bytes.end(), 0)}; }

void TextNode::SetText(std::string_view value) {
  bytes.assign(value.begin(), value.end());
  bytes.push_back(0);
}

TextNode TextNode::Floats(std::string_view name, const std::vector<double>& numbers, std::uint8_t depth) {
  TextNode node = Make(kFloat, name, depth);
  node.SetNumbers(numbers);
  return node;
}

TextNode TextNode::Whole(std::string_view name, long long number, std::uint8_t depth) {
  TextNode node = Make(kSmall, name, depth);
  node.SetNumbers({static_cast<double>(number)});
  return node;
}

TextNode TextNode::Words(std::string_view name, std::string_view text, std::uint8_t depth) {
  TextNode node = Make(kText, name, depth);
  node.SetText(text);
  return node;
}

TextNode TextNode::Group(std::string_view name, std::vector<TextNode> parts, std::uint8_t depth) {
  TextNode node = Make(kGroup, name, depth);
  node.count = static_cast<std::uint16_t>(parts.size());
  node.parts = std::move(parts);
  return node;
}

std::optional<TextDocument> TextDocument::Read(const std::vector<std::uint8_t>& file, std::string& error) {
  TextDocument out;
  if (file.size() < 4 || file[0] != 1) {
    error = "this is not a compiled text file";
    return std::nullopt;
  }
  out.kind.assign(file.begin() + 1, file.begin() + 4);
  if (!ReadNodes(file.data() + 4, file.data() + file.size(), 0, out.parts)) {
    error = "the compiled text file is damaged";
    return std::nullopt;
  }
  return out;
}

std::vector<std::uint8_t> TextDocument::Write() const {
  std::vector<std::uint8_t> out{1};
  out.insert(out.end(), kind.begin(), kind.end());
  for (const TextNode& part : parts)
    WriteNode(part, out);
  return out;
}

} // namespace vexxed

#include "part_file.hpp"

#include "tree_archive.hpp"

#include <algorithm>

namespace vexxed {

std::optional<std::vector<Part>> ParseParts(const std::vector<std::uint8_t>& file, std::string& error) {
  constexpr std::size_t kHead = 8;
  constexpr std::size_t kPartSize = 24;
  constexpr std::uint32_t kGroup = 0xFFFFFFFFu;
  constexpr std::string_view kMark = "SWAP";
  if (file.size() < kHead || !std::equal(kMark.begin(), kMark.end(), file.begin())) {
    error = "the file does not have the expected type";
    return std::nullopt;
  }
  const std::size_t count = Big32(file.data() + 4);
  if (count > (file.size() - kHead) / kPartSize) {
    error = "the file is cut off";
    return std::nullopt;
  }
  std::vector<Part> parts(count);
  for (std::size_t i = 0; i < count; ++i) {
    const std::uint8_t* entry = file.data() + kHead + i * kPartSize;
    Part& part = parts[i];
    part.name.assign(entry, std::find(entry, entry + 4, std::uint8_t{0}));
    part.parent = static_cast<std::int32_t>(Big32(entry + 4));
    if (part.parent < -1 || part.parent >= static_cast<int>(i)) {
      error = "the parts of the file are not in order";
      return std::nullopt;
    }
    const std::size_t offset = Big32(entry + 16);
    const std::size_t size = Big32(entry + 20);
    if (size == kGroup || size == 0)
      continue;
    if (offset > file.size() || size > file.size() - offset) {
      error = "the file is cut off";
      return std::nullopt;
    }
    part.data = file.data() + offset;
    part.size = size;
  }
  return parts;
}

const Part* FindPart(const std::vector<Part>& parts, int parent, std::string_view name) {
  const auto it = std::find_if(parts.begin() + (parent + 1), parts.end(),
                               [&](const Part& part) { return part.parent == parent && part.name == name; });
  return it != parts.end() ? &*it : nullptr;
}

std::string NameOnDisc(const std::uint8_t* text, std::size_t size) {
  std::string name(text, std::find(text, text + size, std::uint8_t{0}));
  name = CleanFileName(name);
  const std::size_t start = name.find("data\\");
  if (start == std::string::npos || name.size() < start + 9 || name[name.size() - 4] != '.')
    return {};
  return name.substr(start) + "x";
}

} // namespace vexxed

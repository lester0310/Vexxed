#include "disc_folders.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <set>
#include <string_view>

namespace vexxed {
namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr std::uint64_t kSector = 2048;
constexpr std::uint32_t kLargestFolder = 1024 * 1024; // far more than any folder of the game has
constexpr int kMostFolders = 16;                      // inside each other; a damaged disc must not lead around in a circle
constexpr std::size_t kMostFiles = 100000;

std::uint32_t Little16(const std::uint8_t* p) { return p[0] | std::uint32_t{p[1]} << 8; }
std::uint32_t Little32(const std::uint8_t* p) { return Little16(p) | Little16(p + 2) << 16; }

bool AreEqual(std::string_view a, std::string_view b) {
  const auto small = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [&](char x, char y) { return small(x) == small(y); });
}

class Walker {
public:
  Walker(const DiscFolders::Reader& read, std::uint64_t start, std::vector<DiscFolders::File>& files)
      : m_read(read), m_start(start), m_files(files) {}

  bool Iso(std::uint32_t sector, std::uint32_t size, const std::string& folder, int depth) {
    Bytes data;
    if (!Folder(sector, size, depth, data))
      return false;
    for (std::size_t at = 0; at < data.size();) {
      const std::size_t length = data[at];
      if (length == 0) {
        at = (at / kSector + 1) * kSector;
        continue;
      }
      constexpr std::size_t kHead = 33;
      if (length < kHead || length > data.size() - at || kHead + data[at + 32] > length)
        return false;
      const std::uint8_t* const entry = &data[at];
      std::string name(reinterpret_cast<const char*>(entry + kHead), entry[32]);
      at += length;
      if (name.size() == 1 && (name[0] == 0 || name[0] == 1)) // the folder itself, and the one above
        continue;
      name.resize(std::min(name.find(';'), name.size())); // a version number follows
      if (!Add(folder + name, Little32(entry + 2), Little32(entry + 10), (entry[25] & 2) != 0, &Walker::Iso, depth))
        return false;
    }
    return true;
  }

  bool Xbox(std::uint32_t sector, std::uint32_t size, const std::string& folder, int depth) {
    Bytes data;
    if (size == 0)
      return true;
    if (!Folder(sector, size, depth, data))
      return false;
    std::vector<std::size_t> open{0};
    std::set<std::size_t> seen;
    while (!open.empty()) {
      const std::size_t at = open.back();
      open.pop_back();
      constexpr std::size_t kHead = 14;
      if (!seen.insert(at).second || at > data.size() || kHead > data.size() - at || data[at + 13] > data.size() - at - kHead)
        return false;
      const std::uint8_t* const entry = &data[at];
      constexpr std::uint32_t kEmpty = 0xFFFF;
      const std::uint32_t left = Little16(entry), right = Little16(entry + 2);
      if (left == kEmpty) // an empty folder
        continue;
      if (left != 0)
        open.push_back(std::size_t{left} * 4);
      if (right != 0 && right != kEmpty)
        open.push_back(std::size_t{right} * 4);
      const std::string name(reinterpret_cast<const char*>(entry + kHead), entry[13]);
      if (!Add(folder + name, Little32(entry + 4), Little32(entry + 8), (entry[12] & 16) != 0, &Walker::Xbox, depth))
        return false;
    }
    return true;
  }

private:
  bool Folder(std::uint32_t sector, std::uint32_t size, int depth, Bytes& data) const {
    if (depth > kMostFolders || size > kLargestFolder)
      return false;
    data.resize(size);
    return m_read(m_start + sector * kSector, data.data(), size);
  }
  bool Add(const std::string& name, std::uint32_t sector, std::uint32_t size, bool isFolder,
           bool (Walker::*walk)(std::uint32_t, std::uint32_t, const std::string&, int), int depth) {
    if (isFolder)
      return (this->*walk)(sector, size, name + "/", depth + 1);
    m_files.push_back({name, m_start + sector * kSector, size});
    return m_files.size() < kMostFiles;
  }

  const DiscFolders::Reader& m_read;
  std::uint64_t m_start;
  std::vector<DiscFolders::File>& m_files;
};

} // namespace

const DiscFolders::File* DiscFolders::Find(std::string_view name) const {
  const auto found = std::find_if(files.begin(), files.end(), [&](const File& file) { return AreEqual(file.name, name); });
  return found == files.end() ? nullptr : &*found;
}

std::optional<DiscFolders> DiscFolders::Read(const Reader& read) {
  DiscFolders folders;
  // Where the game begins: in an image with only the game, and in copies of the three kinds of whole discs
  constexpr std::array<std::uint64_t, 4> kXboxStarts = {0, 0x18300000, 0x0FD90000, 0x02080000};
  constexpr std::string_view kXboxMark = "MICROSOFT*XBOX*MEDIA";
  for (const std::uint64_t start : kXboxStarts) {
    std::array<std::uint8_t, 28> head{};
    if (!read(start + 32 * kSector, head.data(), head.size()) || !std::equal(kXboxMark.begin(), kXboxMark.end(), head.begin()))
      continue;
    folders.console = Console::Xbox;
    if (Walker(read, start, folders.files).Xbox(Little32(&head[20]), Little32(&head[24]), "", 0))
      return folders;
    return std::nullopt;
  }
  std::array<std::uint8_t, 190> head{};
  if (!read(16 * kSector, head.data(), head.size()) || std::memcmp(head.data(), "\1CD001", 6) != 0)
    return std::nullopt;
  if (!Walker(read, 0, folders.files).Iso(Little32(&head[158]), Little32(&head[166]), "", 0))
    return std::nullopt;
  return folders;
}

} // namespace vexxed

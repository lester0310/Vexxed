#include "tree_archive.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace vexxed {
namespace {

constexpr std::uint32_t kEntrySize = 16;

constexpr std::array<std::uint32_t, 256> MakeCrcTable() {
  std::array<std::uint32_t, 256> table{};
  for (std::uint32_t i = 0; i < 256; ++i) {
    std::uint32_t value = i;
    for (int bit = 0; bit < 8; ++bit)
      value = (value & 1) ? (value >> 1) ^ 0xEDB88320u : value >> 1;
    table[i] = value;
  }
  return table;
}

constexpr auto kCrcTable = MakeCrcTable();

std::uint32_t ReadBig32(const std::uint8_t* p) {
  return std::uint32_t{p[0]} << 24 | std::uint32_t{p[1]} << 16 | std::uint32_t{p[2]} << 8 | std::uint32_t{p[3]};
}

} // namespace

std::uint32_t Crc32(const void* data, std::size_t size) {
  const auto* bytes = static_cast<const std::uint8_t*>(data);
  std::uint32_t crc = 0xFFFFFFFFu;
  for (std::size_t i = 0; i < size; ++i)
    crc = kCrcTable[(crc ^ bytes[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

std::string CleanFileName(std::string_view name) {
  std::string clean;
  clean.reserve(name.size());
  for (char letter : name) {
    if (letter >= 'A' && letter <= 'Z')
      letter = static_cast<char>(letter - 'A' + 'a');
    if (letter == '/')
      letter = '\\';
    if (letter != '\\' || clean.empty() || clean.back() != '\\')
      clean += letter;
  }
  while (!clean.empty() && clean.back() == ' ')
    clean.pop_back();
  return clean;
}

// A private photo was left on the disc by mistake. The game does not use it, and Vexxed must never show or extract it.
// It is found by the checksum of its name or of its contents. Do not write its name here.
static bool IsPrivate(const TreeArchive::Entry& entry) { return entry.nameCrc == 0x56531A03u || entry.dataCrc == 0x5A83176Au; }

std::optional<TreeArchive> TreeArchive::Open(Reader reader, std::uint32_t size, std::string& error) {
  std::uint8_t head[4];
  if (size < sizeof(head) || !reader(0, head, sizeof(head))) {
    error = "the archive cannot be read";
    return std::nullopt;
  }
  const std::uint32_t count = ReadBig32(head);
  if (count > (size - sizeof(head)) / kEntrySize) {
    error = "the archive is damaged: its file list is larger than the archive";
    return std::nullopt;
  }

  std::vector<std::uint8_t> table(std::size_t{count} * kEntrySize);
  if (count != 0 && !reader(sizeof(head), table.data(), static_cast<std::uint32_t>(table.size()))) {
    error = "the archive's file list cannot be read";
    return std::nullopt;
  }

  TreeArchive archive;
  archive.m_reader = std::move(reader);
  archive.m_entries.reserve(count);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint8_t* p = table.data() + std::size_t{i} * kEntrySize;
    const Entry entry{ReadBig32(p), ReadBig32(p + 4), ReadBig32(p + 8), ReadBig32(p + 12)};
    if (entry.offset > size || entry.length > size - entry.offset) {
      error = "the archive is damaged: a file lies outside it";
      return std::nullopt;
    }
    if (!archive.m_entries.empty() && entry.nameCrc < archive.m_entries.back().nameCrc) {
      error = "the archive is damaged: its file list is not sorted";
      return std::nullopt;
    }
    if (!IsPrivate(entry))
      archive.m_entries.push_back(entry);
  }
  return archive;
}

const TreeArchive::Entry* TreeArchive::Find(std::string_view name) const {
  const std::string clean = CleanFileName(name);
  const std::uint32_t crc = Crc32(clean.data(), clean.size());
  const auto it = std::lower_bound(m_entries.begin(), m_entries.end(), crc,
                                   [](const Entry& entry, std::uint32_t value) { return entry.nameCrc < value; });
  return it != m_entries.end() && it->nameCrc == crc ? &*it : nullptr;
}

std::optional<std::vector<std::uint8_t>> TreeArchive::Read(const Entry& entry) const {
  std::vector<std::uint8_t> data(entry.length);
  if (entry.length != 0 && !m_reader(entry.offset, data.data(), entry.length))
    return std::nullopt;
  if (Crc32(data.data(), data.size()) != entry.dataCrc)
    return std::nullopt;
  return data;
}

std::optional<TreeArchive> TreeArchive::OpenInner(const Entry& entry, std::string& error) const {
  return Open([reader = m_reader, start = entry.offset](std::uint32_t offset, void* out,
                                                        std::uint32_t size) { return reader(start + offset, out, size); },
              entry.length, error);
}

} // namespace vexxed

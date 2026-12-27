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

namespace {

std::uint32_t ReadLittle32(const std::uint8_t* p) {
  return std::uint32_t{p[3]} << 24 | std::uint32_t{p[2]} << 16 | std::uint32_t{p[1]} << 8 | std::uint32_t{p[0]};
}

std::uint32_t NameCrc(std::string_view name, Console console) {
  const std::string clean = (console == Console::Xbox ? "d:\\" : "") + CleanFileName(name);
  return Crc32(clean.data(), clean.size());
}

} // namespace

std::optional<TreeArchive> TreeArchive::Open(Reader reader, std::uint32_t size, std::string& error, Console console) {
  const auto read32 = console == Console::GameCube ? ReadBig32 : ReadLittle32;
  std::uint8_t head[4];
  if (size < sizeof(head) || !reader(0, head, sizeof(head))) {
    error = "the archive cannot be read";
    return std::nullopt;
  }
  const std::uint32_t count = read32(head);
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
  archive.m_size = size;
  archive.m_console = console;
  archive.m_entries.reserve(count);
  std::uint32_t last = 0;
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint8_t* p = table.data() + std::size_t{i} * kEntrySize;
    const Entry entry{read32(p), read32(p + 4), read32(p + 8), read32(p + 12)};
    if (entry.offset > size || entry.length > size - entry.offset) {
      error = "the archive is damaged: a file lies outside it";
      return std::nullopt;
    }
    if (entry.nameCrc < std::exchange(last, entry.nameCrc)) {
      error = "the archive is damaged: its file list is not sorted";
      return std::nullopt;
    }
    if (!IsPrivate(entry))
      archive.m_entries.push_back(entry);
  }
  return archive;
}

std::optional<std::uint32_t> TreeArchive::Append(Reader reader, std::uint32_t size) {
  const std::uint32_t start = m_size;
  if (size > 0xFFFFFFFFu - start)
    return std::nullopt;
  m_reader = [first = std::move(m_reader), second = std::move(reader), start](std::uint32_t offset, void* out, std::uint32_t wanted) {
    if (offset >= start)
      return second(offset - start, out, wanted);
    return wanted <= start - offset && first(offset, out, wanted);
  };
  m_size += size;
  return start;
}

std::optional<TreeArchive> TreeArchive::Join(std::vector<TreeArchive> archives, std::string& error) {
  if (archives.empty()) {
    error = "there is no archive";
    return std::nullopt;
  }
  TreeArchive all = std::move(archives.front());
  for (std::size_t i = 1; i < archives.size(); ++i) {
    const auto moved = all.Append(std::move(archives[i].m_reader), archives[i].m_size);
    if (!moved) {
      error = "the archives are too large";
      return std::nullopt;
    }
    for (Entry entry : archives[i].m_entries) {
      entry.offset += *moved;
      all.m_entries.push_back(entry);
    }
  }
  std::stable_sort(all.m_entries.begin(), all.m_entries.end(), [](const Entry& a, const Entry& b) { return a.nameCrc < b.nameCrc; });
  return all;
}

bool TreeArchive::Add(std::string_view name, Reader reader, std::uint32_t size) {
  Entry entry{0, size, NameCrc(name, m_console), 0, false};
  if (IsPrivate(entry) || Find(name) != nullptr)
    return false;
  const auto start = Append(std::move(reader), size);
  if (!start)
    return false;
  entry.offset = *start;
  m_entries.insert(std::upper_bound(m_entries.begin(), m_entries.end(), entry, [](const Entry& a, const Entry& b) { return a.nameCrc < b.nameCrc; }), entry);
  return true;
}

const TreeArchive::Entry* TreeArchive::Find(std::string_view name) const {
  const std::uint32_t crc = NameCrc(name, m_console);
  const auto it = std::lower_bound(m_entries.begin(), m_entries.end(), crc,
                                   [](const Entry& entry, std::uint32_t value) { return entry.nameCrc < value; });
  return it != m_entries.end() && it->nameCrc == crc ? &*it : nullptr;
}

std::optional<std::vector<std::uint8_t>> TreeArchive::Read(const Entry& entry) const {
  std::vector<std::uint8_t> data(entry.length);
  if (entry.length != 0 && !m_reader(entry.offset, data.data(), entry.length))
    return std::nullopt;
  if (entry.hasDataCrc && Crc32(data.data(), data.size()) != entry.dataCrc)
    return std::nullopt;
  return data;
}

std::optional<TreeArchive> TreeArchive::OpenInner(const Entry& entry, std::string& error) const {
  return Open([reader = m_reader, start = entry.offset](std::uint32_t offset, void* out,
                                                        std::uint32_t size) { return reader(start + offset, out, size); },
              entry.length, error, m_console);
}

} // namespace vexxed

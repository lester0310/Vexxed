#include "mods/zip_file.hpp"

#include "files/file_stream.hpp"
#include "files/mods.hpp"

#include <zlib.h>

#include <algorithm>
#include <span>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

// The numbers in the file are little-endian.
std::uint32_t Number(std::span<const std::uint8_t> data, std::size_t at, int bytes) {
  std::uint32_t value = 0;
  for (int i = bytes - 1; i >= 0; --i)
    value = value << 8 | data[at + static_cast<std::size_t>(i)];
  return value;
}

constexpr std::uint32_t kLocalMark = 0x04034B50, kEntryMark = 0x02014B50, kEndMark = 0x06054B50;
constexpr std::size_t kLocalSize = 30, kEntrySize = 46, kEndSize = 22, kLongestComment = 0xFFFF;
constexpr std::uint32_t kInLargeRecord = 0xFFFFFFFF; // the real number is in a record for files over 4 GB
constexpr std::uint16_t kStored = 0, kDeflated = 8, kIsLocked = 1;

bool ReadPart(FileStream& file, std::uint64_t offset, std::span<std::uint8_t> out) { return file.Read(offset, out.data(), out.size()); }

bool Inflate(std::span<const std::uint8_t> packed, std::span<std::uint8_t> out) {
  z_stream stream{};
  if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) // negative: without the header of zlib
    return false;
  std::uint8_t none = 0;
  stream.next_in = const_cast<Bytef*>(packed.data());
  stream.avail_in = static_cast<uInt>(packed.size());
  stream.next_out = out.empty() ? &none : out.data();
  stream.avail_out = static_cast<uInt>(out.size());
  const int result = inflate(&stream, Z_FINISH);
  const bool isWhole = result == Z_STREAM_END && stream.avail_out == 0;
  inflateEnd(&stream);
  return isWhole;
}

} // namespace

ZipFile::ZipFile() = default;
ZipFile::ZipFile(ZipFile&&) noexcept = default;
ZipFile& ZipFile::operator=(ZipFile&&) noexcept = default;
ZipFile::~ZipFile() = default;

std::optional<ZipFile> ZipFile::Open(const std::filesystem::path& path, std::string& error) {
  const auto fail = [&](const char* message) {
    error = message;
    return std::nullopt;
  };
  ZipFile zip;
  if (!(zip.m_file = FileStream::Open(PathToText(path))))
    return fail("the file cannot be opened");
  zip.m_length = zip.m_file->Size();
  // The list of files is at the end. Behind it there is only a comment.
  std::vector<std::uint8_t> tail(static_cast<std::size_t>(std::min<std::uint64_t>(zip.m_length, kEndSize + kLongestComment)));
  if (tail.size() < kEndSize || !ReadPart(*zip.m_file, zip.m_length - tail.size(), tail))
    return fail("this is not a .zip file");
  std::size_t end = tail.size() - kEndSize;
  while (Number(tail, end, 4) != kEndMark)
    if (end-- == 0)
      return fail("this is not a .zip file");
  const std::uint32_t count = Number(tail, end + 10, 2), size = Number(tail, end + 12, 4), start = Number(tail, end + 16, 4);
  if (count == 0xFFFF || size == kInLargeRecord || start == kInLargeRecord)
    return fail("this .zip file is too large");
  if (std::uint64_t{start} + size > zip.m_length)
    return fail("this .zip file is damaged");
  std::vector<std::uint8_t> list(size);
  if (!ReadPart(*zip.m_file, start, list))
    return fail("this .zip file is damaged");
  std::size_t at = 0;
  for (std::uint32_t i = 0; i < count; ++i) {
    if (list.size() - at < kEntrySize || Number(list, at, 4) != kEntryMark)
      return fail("this .zip file is damaged");
    const std::size_t nameSize = Number(list, at + 28, 2), more = Number(list, at + 30, 2) + std::size_t{Number(list, at + 32, 2)};
    if (list.size() - at - kEntrySize < nameSize + more)
      return fail("this .zip file is damaged");
    Entry entry;
    entry.flags = static_cast<std::uint16_t>(Number(list, at + 8, 2));
    entry.method = static_cast<std::uint16_t>(Number(list, at + 10, 2));
    entry.crc = Number(list, at + 16, 4);
    entry.packedSize = Number(list, at + 20, 4);
    entry.size = Number(list, at + 24, 4);
    entry.offset = Number(list, at + 42, 4);
    entry.name.assign(reinterpret_cast<const char*>(list.data() + at + kEntrySize), nameSize);
    std::replace(entry.name.begin(), entry.name.end(), '\\', '/'); // some programs on Windows write these
    if (!entry.name.empty() && !entry.name.ends_with('/'))
      zip.m_entries.push_back(std::move(entry));
    at += kEntrySize + nameSize + more;
  }
  return zip;
}

std::optional<std::vector<std::uint8_t>> ZipFile::Read(const Entry& entry, std::string& error) {
  const auto fail = [&](const std::string& message) {
    error = entry.name + ": " + message;
    return std::nullopt;
  };
  if ((entry.flags & kIsLocked) != 0)
    return fail("the .zip file has a password");
  if (entry.size == kInLargeRecord || entry.packedSize == kInLargeRecord || entry.offset == kInLargeRecord)
    return fail("this file is too large");
  if (entry.method != kStored && entry.method != kDeflated)
    return fail("the .zip file is packed in an unusual way; pack it again with the usual settings");
  std::vector<std::uint8_t> head(kLocalSize);
  if (!ReadPart(*m_file, entry.offset, head) || Number(head, 0, 4) != kLocalMark)
    return fail("the .zip file is damaged");
  const std::uint64_t start = std::uint64_t{entry.offset} + kLocalSize + Number(head, 26, 2) + Number(head, 28, 2);
  if (start + entry.packedSize > m_length || (entry.method == kStored && entry.packedSize != entry.size))
    return fail("the .zip file is damaged");
  // A small file cannot become a huge one: deflate makes it at most 1032 times as large.
  if (entry.method == kDeflated && entry.size / 1032 > entry.packedSize)
    return fail("the .zip file is damaged");
  std::vector<std::uint8_t> packed(entry.packedSize);
  if (!packed.empty() && !ReadPart(*m_file, start, packed))
    return fail("the .zip file is damaged");
  std::vector<std::uint8_t> data;
  if (entry.method == kStored) {
    data = std::move(packed);
  } else {
    data.resize(entry.size);
    if (!Inflate(packed, data))
      return fail("the .zip file is damaged");
  }
  if (crc32(crc32(0, nullptr, 0), data.data(), static_cast<uInt>(data.size())) != entry.crc)
    return fail("the .zip file is damaged");
  return data;
}

} // namespace vexxed

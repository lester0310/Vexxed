// Reader for the game's .tre archives ("supertrees").
//
// Format, all numbers big-endian:
//   u32 count
//   count entries of 16 bytes, sorted by name checksum:
//     u32 offset, u32 length, u32 CRC-32 of the clean file name, u32 CRC-32 of the contents
//   the files, without gaps
// Names are not stored. The rules for names and look-ups follow CTreeFile and CTreeFileManager
// of Vexx Decompiled (tree_file.cpp, save_files_front.cpp).
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

std::uint32_t Crc32(const void* data, std::size_t size);

// Lower case, single backslashes, no spaces at the end.
std::string CleanFileName(std::string_view name);

class TreeArchive {
public:
  struct Entry {
    std::uint32_t offset;
    std::uint32_t length;
    std::uint32_t nameCrc;
    std::uint32_t dataCrc;

    // The reader skips this entry and the installer must zero its span.
    bool IsPrivate() const { return nameCrc == 0x56531A03u || dataCrc == 0x5A83176Au; }
  };

  // Reads `size` bytes at `offset`. Returns false if that is not possible.
  using Reader = std::function<bool(std::uint32_t offset, void* out, std::uint32_t size)>;

  // Returns nothing, and a message in `error`, if the data is not a valid archive.
  static std::optional<TreeArchive> Open(Reader reader, std::uint32_t size, std::string& error);

  // Without a private photo that was left on the disc by mistake, see Open
  const std::vector<Entry>& Entries() const { return m_entries; }
  const Entry* Find(std::string_view name) const;

  // Reads a whole file and compares it with its checksum.
  std::optional<std::vector<std::uint8_t>> Read(const Entry& entry) const;

  // Opens a file of this archive that is an archive itself, without reading all of it.
  std::optional<TreeArchive> OpenInner(const Entry& entry, std::string& error) const;

private:
  Reader m_reader;
  std::vector<Entry> m_entries;
};

} // namespace vexxed

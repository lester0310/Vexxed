// Reader for the game's .tre archives ("supertrees").
//
// Format, all numbers big-endian on the GameCube and little-endian on the other consoles:
//   u32 count
//   count entries of 16 bytes, sorted by name checksum:
//     u32 offset, u32 length, u32 CRC-32 of the clean file name, u32 CRC-32 of the contents
//   the files, without gaps
// On the Xbox the checksum is that of d:\ and the name, and the files are spread over three archives.
// Names are not stored. The rules for names and look-ups follow CTreeFile and CTreeFileManager
// of Vexx Decompiled (tree_file.cpp, save_files_front.cpp).
#pragma once

#include "console.hpp"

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
    bool hasDataCrc = true;

    // A private photo was left on the disc by mistake. The game does not use it, and Vexxed must never show or extract it.
    // The reader skips this entry, and the installer must zero its span. It is found by the checksum of its name, also as the
    // Xbox writes names, or of its contents. Do not write its name here.
    bool IsPrivate() const { return nameCrc == 0x56531A03u || nameCrc == 0x3184686Fu || dataCrc == 0x5A83176Au; }
  };

  // Reads `size` bytes at `offset`. Returns false if that is not possible.
  using Reader = std::function<bool(std::uint32_t offset, void* out, std::uint32_t size)>;

  // Returns nothing, and a message in `error`, if the data is not a valid archive.
  static std::optional<TreeArchive> Open(Reader reader, std::uint32_t size, std::string& error, Console console = Console::GameCube);

  // Makes one archive of several. If a file is in more than one, the first archive counts.
  static std::optional<TreeArchive> Join(std::vector<TreeArchive> archives, std::string& error);
  // Adds a file that lies beside the archive. Returns false if there is no room, or if the archive has it already.
  bool Add(std::string_view name, Reader reader, std::uint32_t size);

  bool IsPs2Prototype() const { return m_ps2Prototype; }
  Console MadeFor() const { return m_console; }

  // Without a private photo that was left on the disc by mistake, see Open
  const std::vector<Entry>& Entries() const { return m_entries; }
  const Entry* Find(std::string_view name) const;

  // Reads a whole file and compares it with its checksum.
  std::optional<std::vector<std::uint8_t>> Read(const Entry& entry) const;
  // Reads the first `size` bytes without checking the checksum of the whole file.
  bool Peek(const Entry& entry, void* out, std::uint32_t size) const;

  // Opens a file of this archive that is an archive itself, without reading all of it.
  std::optional<TreeArchive> OpenInner(const Entry& entry, std::string& error) const;

private:
  // Makes the files of `reader` a part of this archive. Returns how far they have moved, or nothing if there is no room.
  std::optional<std::uint32_t> Append(Reader reader, std::uint32_t size);

  Reader m_reader;
  std::uint32_t m_size = 0;
  friend class GameDisc;
  bool m_ps2Prototype = false;
  Console m_console = Console::GameCube;
  std::vector<Entry> m_entries;
};

} // namespace vexxed

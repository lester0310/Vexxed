// Reader for the folders of a PlayStation 2 disc image (ISO 9660) and of an Xbox one (XDVDFS).
//
// ISO 9660, sectors of 2048 bytes: sector 16 begins with 1, "CD001"; at 156 is the entry of the first folder. An entry:
//   u8 size, u8, u32 first sector (little-endian, then big-endian), u32 size (the same), ..., at 25 u8 flags (2: a folder), at 32 u8
//   length of the name, the name. An entry never crosses the end of a sector; 0 as its size means: go on in the next one.
// XDVDFS, little-endian: sector 32 begins with "MICROSOFT*XBOX*MEDIA", u32 first sector and u32 size of the first folder. The files of
//   a folder form a tree. An entry: u16 left, u16 right (both in steps of 4 bytes from the start of the folder), u32 first sector,
//   u32 size, u8 flags (16: a folder), u8 length of the name, the name. In a copy of a whole disc, the part with the game comes after
//   a part for movies.
#pragma once

#include "console.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

struct DiscFolders {
  struct File {
    std::string name; // with its folders, such as DATA/VIDEOS/CINE1-EN.PSS
    std::uint64_t offset = 0;
    std::uint32_t size = 0;
  };
  // Reads `size` bytes at `offset`. Returns false if that is not possible.
  using Reader = std::function<bool(std::uint64_t offset, void* out, std::size_t size)>;

  Console console = Console::PlayStation2;
  std::vector<File> files;

  // Capital letters do not matter. Returns null if there is no such file.
  const File* Find(std::string_view name) const;

  // Returns nothing if the image is of neither kind, or damaged.
  static std::optional<DiscFolders> Read(const Reader& read);
};

} // namespace vexxed

// Reads .zip files, as mods are shared. Knows files that are stored or deflated, as all usual programs write them.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class FileStream;

class ZipFile {
public:
  ZipFile(ZipFile&&) noexcept;
  ZipFile& operator=(ZipFile&&) noexcept;
  ~ZipFile();

  struct Entry {
    std::string name; // with / between the folders. It comes from the file, so it can be anything, also a path that leads out of a folder.
    std::uint32_t size = 0;

  private:
    friend class ZipFile;
    std::uint32_t packedSize = 0, offset = 0, crc = 0;
    std::uint16_t method = 0, flags = 0;
  };

  // Returns nothing, and a message in `error`, if it is not a .zip file, or damaged.
  static std::optional<ZipFile> Open(const std::filesystem::path& path, std::string& error);

  // Without the folders
  const std::vector<Entry>& Entries() const { return m_entries; }
  // Never gives more than `size` of the entry.
  std::optional<std::vector<std::uint8_t>> Read(const Entry& entry, std::string& error);

private:
  ZipFile();

  std::unique_ptr<FileStream> m_file;
  std::uint64_t m_length = 0;
  std::vector<Entry> m_entries;
};

} // namespace vexxed

#include "game_disc.hpp"

#include <aurora/dvd.h>
#include <dolphin/dvd.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <limits>
#include <mutex>
#include <system_error>

namespace vexxed {
namespace {

constexpr char kGameId[] = "GJXP51";
constexpr std::uint32_t kSector = 32; // the DVD library reads whole blocks of 32 bytes, into aligned memory
constexpr std::uint32_t kChunk = 1024 * 1024;

// Adds the files of a folder and of those in it. `folder` ends with a slash.
void AddFiles(const std::string& folder, int depth, std::vector<GameDisc::FileName>& files) {
  constexpr int kMostFolders = 16; // inside each other; a damaged disc must not lead around in a circle
  DVDDir dir{};
  if (depth > kMostFolders || !DVDOpenDir(folder.c_str(), &dir))
    return;
  DVDDirEntry entry{};
  while (DVDReadDir(&dir, &entry)) {
    const std::string name = folder + entry.name;
    if (entry.isDir) {
      AddFiles(name + "/", depth + 1, files);
      continue;
    }
    DVDFileInfo info{};
    if (DVDFastOpen(static_cast<s32>(entry.entryNum), &info)) {
      files.push_back({name.substr(1), info.length});
      DVDClose(&info);
    }
  }
  DVDCloseDir(&dir);
}

} // namespace

// The game reads from several threads: a level can load while sounds or a movie play.
struct GameDisc::File {
  std::uint32_t size = 0;

  virtual ~File() = default;
  bool Read(std::uint32_t offset, void* out, std::uint32_t wanted) {
    const std::lock_guard lock(m_mutex);
    return offset <= size && wanted <= size - offset && ReadPart(offset, static_cast<std::uint8_t*>(out), wanted);
  }

private:
  virtual bool ReadPart(std::uint32_t offset, std::uint8_t* out, std::uint32_t wanted) = 0;
  std::mutex m_mutex;
};

struct GameDisc::FileOnDisc : File {
  static std::shared_ptr<File> Open(const std::string& name) {
    auto file = std::make_shared<FileOnDisc>();
    if (!DVDOpen(("/" + name).c_str(), &file->info))
      return nullptr;
    file->isOpen = true;
    file->size = file->info.length;
    return file;
  }

  ~FileOnDisc() override {
    if (isOpen)
      DVDClose(&info);
  }

private:
  DVDFileInfo info{};
  bool isOpen = false;
  std::unique_ptr<std::uint8_t[]> memory = std::make_unique<std::uint8_t[]>(kChunk + kSector);

  bool ReadPart(std::uint32_t offset, std::uint8_t* target, std::uint32_t wanted) override {
    const auto address = reinterpret_cast<std::uintptr_t>(memory.get());
    std::uint8_t* const buffer = memory.get() + (kSector - address % kSector) % kSector;
    while (wanted != 0) {
      const std::uint32_t start = offset & ~(kSector - 1);
      const std::uint32_t skip = offset - start;
      const std::uint32_t part = std::min(wanted, kChunk - skip);
      const std::uint32_t blocks = (skip + part + kSector - 1) & ~(kSector - 1);
      const s32 done = DVDReadPrio(&info, buffer, static_cast<s32>(blocks), static_cast<s32>(start), 2);
      if (done < 0 || static_cast<std::uint32_t>(done) < skip + part)
        return false;
      std::memcpy(target, buffer + skip, part);
      target += part;
      offset += part;
      wanted -= part;
    }
    return true;
  }
};

struct GameDisc::FileInFolder : File {
  static std::shared_ptr<File> Open(const std::filesystem::path& path) {
    std::error_code problem;
    const std::uintmax_t length = std::filesystem::is_regular_file(path, problem) ? std::filesystem::file_size(path, problem) : 0;
    auto file = std::make_shared<FileInFolder>();
    file->stream.open(path, std::ios::binary);
    if (problem || length == 0 || length > std::numeric_limits<std::uint32_t>::max() || !file->stream)
      return nullptr;
    file->size = static_cast<std::uint32_t>(length);
    return file;
  }

private:
  std::ifstream stream;

  bool ReadPart(std::uint32_t offset, std::uint8_t* out, std::uint32_t wanted) override {
    stream.clear(); // an error of the last time must not stay
    stream.seekg(static_cast<std::streamoff>(offset));
    return static_cast<bool>(stream.read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(wanted)));
  }
};

GameDisc::GameDisc() = default;

GameDisc::~GameDisc() {
  m_archive.reset();
  if (m_folder.empty())
    aurora_dvd_close();
}

std::unique_ptr<GameDisc> GameDisc::Open(const std::string& path, std::string& error) {
  std::error_code problem;
  const std::filesystem::path place(std::u8string(path.begin(), path.end()));
  if (std::filesystem::is_directory(place, problem)) {
    std::unique_ptr<GameDisc> folder(new GameDisc);
    folder->m_folder = place;
    if (!(folder->m_archive = FileInFolder::Open(place / kArchive))) {
      error = "This folder is not a complete game folder: " + std::string(kArchive) + " cannot be read in " + path;
      return nullptr;
    }
    return folder;
  }
  if (!aurora_dvd_open(path.c_str())) {
    error = "This file cannot be opened as a GameCube disc image: " + path;
    return nullptr;
  }
  DVDInit();
  std::unique_ptr<GameDisc> disc(new GameDisc);

  const DVDDiskID* id = DVDGetCurrentDiskID();
  const std::string found = std::string(id->gameName, sizeof(id->gameName)) + std::string(id->company, sizeof(id->company));
  if (found != kGameId) {
    error = "This disc is " + found + ". Vexxed needs the European GameCube version of Vexx, " + kGameId + ".";
    return nullptr;
  }

  if (!(disc->m_archive = FileOnDisc::Open(kArchive))) {
    error = "The disc image is incomplete: " + std::string(kArchive) + " is missing.";
    return nullptr;
  }
  return disc;
}

std::optional<TreeArchive> GameDisc::OpenArchive(std::string& error) const {
  File* file = m_archive.get();
  return TreeArchive::Open([file](std::uint32_t offset, void* out, std::uint32_t size) { return file->Read(offset, out, size); },
                           file->size, error);
}

std::vector<GameDisc::FileName> GameDisc::ListFiles() const {
  std::vector<FileName> files;
  if (m_folder.empty()) {
    AddFiles("/", 0, files);
    return files;
  }
  std::error_code problem;
  for (std::filesystem::recursive_directory_iterator i(m_folder, problem), end; !problem && i != end; i.increment(problem)) {
    std::error_code unreadable;
    if (!i->is_regular_file(unreadable))
      continue;
    const std::u8string name = i->path().lexically_relative(m_folder).generic_u8string();
    files.push_back({std::string(name.begin(), name.end()), static_cast<std::uint32_t>(i->file_size(unreadable))});
  }
  std::sort(files.begin(), files.end(), [](const FileName& a, const FileName& b) { return a.name < b.name; }); // as on the disc
  return files;
}

std::optional<GameDisc::OpenedFile> GameDisc::OpenFile(const std::string& name) const {
  const auto file = m_folder.empty() ? FileOnDisc::Open(name) : FileInFolder::Open(m_folder / std::u8string(name.begin(), name.end()));
  if (!file)
    return std::nullopt;
  return OpenedFile{[file](std::uint32_t offset, void* out, std::uint32_t wanted) { return file->Read(offset, out, wanted); }, file->size};
}

} // namespace vexxed

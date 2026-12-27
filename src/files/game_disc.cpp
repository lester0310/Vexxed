#include "game_disc.hpp"

#include "disc_folders.hpp"

#include <aurora/dvd.h>
#include <dolphin/dvd.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

constexpr std::string_view kGameName = "GJX"; // the fourth letter is the region, and the last two are the publisher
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

struct GameDisc::File {
  DVDFileInfo info{};
  bool open = false;
  std::unique_ptr<std::uint8_t[]> memory = std::make_unique<std::uint8_t[]>(kChunk + kSector);

  ~File() {
    if (open)
      DVDClose(&info);
  }

  bool Read(std::uint32_t offset, void* out, std::uint32_t size) {
    const auto address = reinterpret_cast<std::uintptr_t>(memory.get());
    std::uint8_t* const buffer = memory.get() + (kSector - address % kSector) % kSector;
    auto* target = static_cast<std::uint8_t*>(out);
    while (size != 0) {
      const std::uint32_t start = offset & ~(kSector - 1);
      const std::uint32_t skip = offset - start;
      const std::uint32_t part = std::min(size, kChunk - skip);
      const std::uint32_t wanted = (skip + part + kSector - 1) & ~(kSector - 1);
      const s32 done = DVDReadPrio(&info, buffer, static_cast<s32>(wanted), static_cast<s32>(start), 2);
      if (done < 0 || static_cast<std::uint32_t>(done) < skip + part)
        return false;
      std::memcpy(target, buffer + skip, part);
      target += part;
      offset += part;
      size -= part;
    }
    return true;
  }
};

struct GameDisc::Image {
  std::ifstream file;
  DiscFolders folders;

  bool Read(std::uint64_t offset, void* out, std::size_t size) {
    file.clear();
    file.seekg(static_cast<std::streamoff>(offset));
    file.read(static_cast<char*>(out), static_cast<std::streamsize>(size));
    return static_cast<std::size_t>(file.gcount()) == size;
  }
};

GameDisc::GameDisc() = default;

GameDisc::~GameDisc() {
  m_archives.clear();
  if (!m_image)
    aurora_dvd_close();
}

namespace {

std::string RegionOf(char letter) {
  switch (letter) {
  case 'E': return "North America";
  case 'P': return "Europe";
  case 'J': return "Japan";
  case 'D': return "Germany";
  case 'F': return "France";
  case 'S': return "Spain";
  case 'I': return "Italy";
  default: return "unknown region";
  }
}

// From SYSTEM.CNF, with a line such as BOOT2 = cdrom0:\SLES_504.81;1
std::string DescribePlayStation2(std::string_view settings) {
  std::string_view program = settings.substr(0, settings.find(';'));
  program.remove_prefix(std::min(program.find_last_of("\\:") + 1, program.size())); // npos + 1 is 0
  const std::string region = program.starts_with("SLES") || program.starts_with("SCES")   ? "Europe"
                             : program.starts_with("SLUS") || program.starts_with("SCUS") ? "North America"
                             : program.starts_with("SLPM") || program.starts_with("SLPS") ? "Japan"
                                                                                          : "early version";
  return "PlayStation 2, " + region + " (" + std::string(program) + ")";
}

} // namespace

std::unique_ptr<GameDisc> GameDisc::Open(const std::string& path, std::string& error) {
  std::unique_ptr<GameDisc> disc(new GameDisc);
  std::vector<std::string> names;
  auto image = std::make_shared<Image>();
  image->file.open(std::filesystem::path(path), std::ios::binary);
  if (!image->file) {
    disc->m_image = std::move(image); // Aurora has nothing open
    error = "This file cannot be opened: " + path;
    return nullptr;
  }
  if (auto folders = DiscFolders::Read([&](std::uint64_t offset, void* out, std::size_t size) { return image->Read(offset, out, size); })) {
    image->folders = std::move(*folders);
    disc->m_console = image->folders.console;
    disc->m_image = std::move(image);
    if (disc->m_console == Console::Xbox) {
      disc->m_description = "Xbox";
      names = {"supertree0.tre", "supertree1.tre", "supertree2.tre"};
    } else {
      std::string settings;
      if (const auto file = disc->OpenFile("SYSTEM.CNF"); file && file->size < 4096) {
        settings.resize(file->size);
        if (!file->read(0, settings.data(), file->size))
          settings.clear();
      }
      disc->m_description = DescribePlayStation2(settings);
      names = {"STREE0.TRE", "VEXX/STREE0.TRE"}; // the second is on discs with several demos
    }
  } else {
    if (!aurora_dvd_open(path.c_str())) {
      disc->m_image = std::move(image);
      error = "This file cannot be opened as a disc image of the GameCube, PlayStation 2 or Xbox: " + path;
      return nullptr;
    }
    DVDInit();
    const DVDDiskID* id = DVDGetCurrentDiskID();
    const std::string found = std::string(id->gameName, sizeof(id->gameName)) + std::string(id->company, sizeof(id->company));
    if (!found.starts_with(kGameName)) {
      error = "This disc is " + found + ". It is not Vexx, whose names begin with " + std::string(kGameName) + ".";
      return nullptr;
    }
    disc->m_description = "GameCube, " + RegionOf(found[3]) + " (" + found + ")";
    names = {"supertree0.tre"};
  }
  for (const std::string& name : names)
    if (auto file = disc->OpenFile(name))
      disc->m_archives.push_back(std::move(*file));
  const std::size_t needed = disc->m_console == Console::Xbox ? names.size() : 1;
  if (disc->m_archives.size() < needed) {
    error = "This is not a disc of Vexx, or it is incomplete: " + names[0] + " is missing.";
    return nullptr;
  }
  return disc;
}

std::optional<TreeArchive> GameDisc::OpenArchive(std::string& error) const {
  std::vector<TreeArchive> archives;
  for (const OpenedFile& file : m_archives) {
    auto archive = TreeArchive::Open(file.read, file.size, error, m_console);
    if (!archive)
      return std::nullopt;
    archives.push_back(std::move(*archive));
  }
  auto all = TreeArchive::Join(std::move(archives), error);
  if (!all || m_console == Console::GameCube)
    return all;
  // The other consoles have some files beside the archive.
  if (const auto levels = OpenFile("GAME.TXT"))
    all->Add("game.txt", levels->read, levels->size);
  if (const auto sounds = OpenFile("data/sound/sound0.tre"))
    all->Add("data\\sound\\sound0.tre", sounds->read, sounds->size);
  return all;
}

std::vector<GameDisc::FileName> GameDisc::ListFiles() const {
  std::vector<FileName> files;
  if (m_image) {
    for (const DiscFolders::File& file : m_image->folders.files)
      files.push_back({file.name, file.size});
    return files;
  }
  AddFiles("/", 0, files);
  return files;
}

std::optional<GameDisc::OpenedFile> GameDisc::OpenFile(const std::string& name) const {
  if (m_image) {
    const DiscFolders::File* const found = m_image->folders.Find(name);
    if (found == nullptr)
      return std::nullopt;
    return OpenedFile{[image = m_image, start = found->offset, size = found->size](std::uint32_t offset, void* out, std::uint32_t wanted) {
                        return offset <= size && wanted <= size - offset && image->Read(start + offset, out, wanted);
                      },
                      found->size};
  }
  const auto file = std::make_shared<File>();
  if (!DVDOpen(("/" + name).c_str(), &file->info))
    return std::nullopt;
  file->open = true;
  const std::uint32_t size = file->info.length;
  return OpenedFile{[file, size](std::uint32_t offset, void* out, std::uint32_t wanted) {
                      return offset <= size && wanted <= size - offset && file->Read(offset, out, wanted);
                    },
                    size};
}

} // namespace vexxed

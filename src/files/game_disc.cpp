#include "game_disc.hpp"

#include "disc_folders.hpp"

#include <aurora/dvd.h>
#include <dolphin/dvd.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <mutex>
#include <string_view>
#include <system_error>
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

struct GameDisc::Image {
  std::ifstream file;
  DiscFolders folders;

  bool Read(std::uint64_t offset, void* out, std::size_t size) {
    const std::lock_guard lock(m_mutex); // all files of the disc share this one
    file.clear();
    file.seekg(static_cast<std::streamoff>(offset));
    file.read(static_cast<char*>(out), static_cast<std::streamsize>(size));
    return static_cast<std::size_t>(file.gcount()) == size;
  }

private:
  std::mutex m_mutex;
};

struct GameDisc::FileInImage : File {
  FileInImage(std::shared_ptr<Image> from, const DiscFolders::File& found) : image(std::move(from)), start(found.offset) { size = found.size; }

private:
  std::shared_ptr<Image> image;
  std::uint64_t start;

  bool ReadPart(std::uint32_t offset, std::uint8_t* out, std::uint32_t wanted) override { return image->Read(start + offset, out, wanted); }
};

GameDisc::GameDisc() = default;

GameDisc::~GameDisc() {
  m_archives.clear();
  if (m_isOpenInAurora)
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
std::string DescribePlayStation2(std::string_view settings, bool& prototype) {
  std::string_view program = settings.substr(0, settings.find(';'));
  program.remove_prefix(std::min(program.find_last_of("\\:") + 1, program.size())); // npos + 1 is 0
  while (!program.empty() && (program.back() == '\r' || program.back() == '\n' || program.back() == ' '))
    program.remove_suffix(1);
  prototype = program == "XXXX_123.45";
  if (program.empty())
    return "PlayStation 2";
  const std::string region = program.starts_with("SLES") || program.starts_with("SCES")   ? "Europe"
                             : program.starts_with("SLUS") || program.starts_with("SCUS") ? "North America"
                             : program.starts_with("SLPM") || program.starts_with("SLPS") ? "Japan"
                             : program.find("DEMO") != std::string_view::npos             ? "demo"
                                                                                          : "early version";
  return "PlayStation 2, " + region + " (" + std::string(program) + ")";
}

} // namespace

std::unique_ptr<GameDisc> GameDisc::Open(const std::string& path, std::string& error) {
  std::error_code problem;
  const std::filesystem::path place(std::u8string(path.begin(), path.end()));
  std::unique_ptr<GameDisc> disc(new GameDisc);
  std::vector<std::string> names = {kArchive};
  if (std::filesystem::is_directory(place, problem)) {
    disc->m_folder = place;
    if (auto a0 = disc->Find("supertree0.tre"), a1 = disc->Find("supertree1.tre"), a2 = disc->Find("supertree2.tre");
        a0 && a1 && a2) {
      disc->m_console = Console::Xbox;
      disc->m_description = "Xbox, from a folder";
      disc->m_archives = {std::move(a0), std::move(a1), std::move(a2)};
      return disc;
    }
    if (auto ps2 = disc->Find("STREE0.TRE"); ps2 || (ps2 = disc->Find("stree0.tre")) || (ps2 = disc->Find("VEXX/STREE0.TRE"))) {
      disc->m_console = Console::PlayStation2;
      std::string settings;
      if (auto cnf = disc->Find("SYSTEM.CNF"); (cnf || (cnf = disc->Find("system.cnf"))) && cnf->size < 4096) {
        settings.resize(cnf->size);
        if (!cnf->Read(0, settings.data(), cnf->size))
          settings.clear();
      }
      disc->m_description = settings.empty() ? "PlayStation 2, from a folder" : DescribePlayStation2(settings, disc->m_ps2Prototype);
      disc->m_archives.push_back(std::move(ps2));
      return disc;
    }
    disc->m_description = "GameCube, from a folder";
    if (auto archive = disc->Find(kArchive)) {
      disc->m_archives.push_back(std::move(archive));
      return disc;
    }
    error = "This folder is not a complete game folder: " + std::string(kArchive) + " cannot be read in " + path;
    return nullptr;
  }

  auto image = std::make_shared<Image>();
  image->file.open(place, std::ios::binary);
  if (!image->file) {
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
      if (const auto file = disc->Find("SYSTEM.CNF"); file && file->size < 4096) {
        settings.resize(file->size);
        if (!file->Read(0, settings.data(), file->size))
          settings.clear();
      }
      disc->m_description = DescribePlayStation2(settings, disc->m_ps2Prototype);
      names = {"STREE0.TRE", "VEXX/STREE0.TRE"}; // the second is on discs with several demos
    }
  } else {
    if (!aurora_dvd_open(path.c_str())) {
      error = "This file cannot be opened as a disc image of the GameCube, PlayStation 2 or Xbox: " + path;
      return nullptr;
    }
    disc->m_isOpenInAurora = true;
    DVDInit();
    const DVDDiskID* id = DVDGetCurrentDiskID();
    const std::string found = std::string(id->gameName, sizeof(id->gameName)) + std::string(id->company, sizeof(id->company));
    if (!found.starts_with(kGameName)) {
      error = "This disc is " + found + ". It is not Vexx, whose names begin with " + std::string(kGameName) + ".";
      return nullptr;
    }
    disc->m_description = "GameCube, " + RegionOf(found[3]) + " (" + found + ")";
  }
  for (const std::string& name : names)
    if (auto file = disc->Find(name))
      disc->m_archives.push_back(std::move(file));
  const std::size_t needed = disc->m_console == Console::Xbox ? names.size() : 1;
  if (disc->m_archives.size() < needed) {
    error = "This is not a disc of Vexx, or it is incomplete: " + names[0] + " is missing.";
    return nullptr;
  }
  return disc;
}

std::shared_ptr<GameDisc::File> GameDisc::Find(const std::string& name) const {
  if (!m_folder.empty())
    return FileInFolder::Open(m_folder / std::u8string(name.begin(), name.end()));
  if (!m_image)
    return FileOnDisc::Open(name);
  const DiscFolders::File* const found = m_image->folders.Find(name);
  return found ? std::make_shared<FileInImage>(m_image, *found) : nullptr;
}

std::optional<TreeArchive> GameDisc::OpenArchive(std::string& error) const {
  std::vector<TreeArchive> archives;
  for (const auto& file : m_archives) {
    // Not shared: `file` must not outlive the disc, see the header.
    auto archive = TreeArchive::Open([one = file.get()](std::uint32_t offset, void* out, std::uint32_t size) { return one->Read(offset, out, size); },
                                     file->size, error, m_console);
    if (!archive)
      return std::nullopt;
    archives.push_back(std::move(*archive));
  }
  auto all = TreeArchive::Join(std::move(archives), error);
  if (!all || m_console == Console::GameCube)
    return all;
  all->m_ps2Prototype = m_ps2Prototype;
  // The other consoles have some files beside the archive.
  for (const char* name : {"GAME.TXT", "Game.txt", "game.txt"}) {
    if (const auto levels = OpenFile(name)) {
      all->Add("game.txt", levels->read, levels->size);
      break;
    }
  }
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
  const auto file = Find(name);
  if (!file)
    return std::nullopt;
  return OpenedFile{[file](std::uint32_t offset, void* out, std::uint32_t wanted) { return file->Read(offset, out, wanted); }, file->size};
}

} // namespace vexxed

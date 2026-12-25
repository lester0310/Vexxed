#include "game_disc.hpp"

#include <aurora/dvd.h>
#include <dolphin/dvd.h>

#include <algorithm>
#include <cstring>

namespace vexxed {
namespace {

constexpr char kGameId[] = "GJXP51";
constexpr char kArchive[] = "/supertree0.tre";
constexpr std::uint32_t kSector = 32; // the DVD library reads whole blocks of 32 bytes, into aligned memory
constexpr std::uint32_t kChunk = 1024 * 1024;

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

GameDisc::GameDisc() = default;

GameDisc::~GameDisc() {
  m_archive.reset();
  aurora_dvd_close();
}

std::unique_ptr<GameDisc> GameDisc::Open(const std::string& path, std::string& error) {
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

  disc->m_archive = std::make_unique<File>();
  if (!DVDOpen(kArchive, &disc->m_archive->info)) {
    error = "The disc image is incomplete: supertree0.tre is missing.";
    return nullptr;
  }
  disc->m_archive->open = true;
  return disc;
}

std::optional<TreeArchive> GameDisc::OpenArchive(std::string& error) const {
  File* file = m_archive.get();
  return TreeArchive::Open([file](std::uint32_t offset, void* out, std::uint32_t size) { return file->Read(offset, out, size); },
                           file->info.length, error);
}

} // namespace vexxed

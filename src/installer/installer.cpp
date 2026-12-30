#include "installer.hpp"
#include "release.hpp"
#include "sha1.hpp"
#include "files/file_stream.hpp"
#include "files/game_disc.hpp"

#include <SDL3/SDL_stdinc.h>
#include <nod.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <utility>
#if defined(__linux__) && !defined(__ANDROID__)
#include <fcntl.h>
#endif

namespace vexxed::installer {
namespace fs = std::filesystem;
namespace {

using Bytes = std::vector<std::uint8_t>;
using Handle = std::unique_ptr<NodHandle, decltype(&nod_free)>;
constexpr std::uint32_t kChunk = 1024 * 1024;

void Require(bool ok, const char* message) {
  if (!ok)
    throw std::runtime_error(message);
}

std::uint32_t Big32(const std::uint8_t* p) {
  return std::uint32_t{p[0]} << 24 | std::uint32_t{p[1]} << 16 | std::uint32_t{p[2]} << 8 | p[3];
}

// We own only a directory we created ourselves. Do not replace a folder
// installed by another process, even if it appeared during verification.
struct Staging {
  fs::path path;
  explicit Staging(const fs::path& game) : path(game.parent_path() / "game.partial") {
    Require(fs::create_directory(path), "An installation is already in progress. If it stopped, move game.partial aside and retry.");
  }
  ~Staging() {
    std::error_code ignored;
    if (!path.empty())
      fs::remove_all(path, ignored);
  }
  void Publish(const fs::path& game) {
#if defined(_WIN32)
    const bool ok = MoveFileW(path.c_str(), game.c_str()) != 0;
#elif defined(__APPLE__)
    const bool ok = renamex_np(path.c_str(), game.c_str(), RENAME_EXCL) == 0;
#elif defined(__ANDROID__)
    // Before Android 11 there is no renameat2, and the shared storage may refuse its flag. Nothing but this app writes here, and
    // renaming over a folder that has files fails.
    std::error_code problem;
    bool ok = !fs::exists(game, problem) && !problem;
    if (ok) {
      fs::rename(path, game, problem);
      ok = !problem;
    }
#else
    const bool ok = renameat2(AT_FDCWD, path.c_str(), AT_FDCWD, game.c_str(), RENAME_NOREPLACE) == 0;
#endif
    Require(ok, "Cannot finish setup. Check permissions and whether a game folder already exists.");
    path.clear();
  }
};

// nod closes the file, also if this fails.
NodResult OpenDisc(const std::string& image, const NodDiscOptions& options, NodHandle** out) {
  auto file = FileStream::Open(image);
  if (!file)
    return NOD_RESULT_ERR_IO;
  const NodDiscStream stream{
      .user_data = file.release(),
      .read_at = [](void* data, std::uint64_t offset, void* target, std::size_t size) {
        return static_cast<std::int64_t>(static_cast<FileStream*>(data)->ReadSome(offset, target, size));
      },
      .stream_len = [](void* data) { return static_cast<std::int64_t>(static_cast<FileStream*>(data)->Size()); },
      .close = [](void* data) { delete static_cast<FileStream*>(data); },
  };
  return nod_disc_open_stream(&stream, &options, out);
}

Handle OpenFile(NodHandle* partition, const File& file) {
  NodNodeKind kind{};
  std::uint32_t size = 0;
  const auto index = nod_partition_find_file(partition, file.path, &kind, &size);
  NodHandle* raw = nullptr;
  Require(index != NOD_FST_STOP && kind == NOD_NODE_KIND_FILE && size == file.size &&
              nod_partition_open_file(partition, index, &raw) == NOD_RESULT_OK,
          "A required file is missing or has the wrong size. Try a complete GJXP51 image.");
  return Handle(raw, nod_free);
}

class Extraction {
  const std::stop_token m_stop;
  const std::function<void(Progress)>& m_report;
  Bytes m_chunk = Bytes(kChunk);
  Progress m_progress{.extracting = true};
  std::uint64_t m_done = 0;

  void CheckStop() const {
    if (m_stop.stop_requested())
      throw std::runtime_error("Setup canceled.");
  }

  // Keep a single progress bar across hashing, copying and checking the staged files.
  void Advance(Step step, std::uint32_t bytes, std::uint64_t total = kTotal) {
    CheckStop();
    m_done += bytes;
    const int percent = step == Step::Disc ? int(35 * m_done / total)
                      : step == Step::Verify ? 85 + int(15 * m_done / total)
                                             : 35 + int(50 * m_done / total);
    if (step != m_progress.step || percent != m_progress.percent) {
      m_progress.step = step;
      m_progress.percent = percent;
      m_report(m_progress);
    }
  }

  void Read(NodHandle* file, std::uint8_t* out, std::uint32_t size) const {
    while (size) {
      CheckStop();
      const auto n = nod_read(file, out, size);
      Require(n > 0, "Could not read the disc image. Check the file and try again.");
      out += n;
      size -= static_cast<std::uint32_t>(n);
    }
  }

  void CheckDisc(NodHandle* disc) {
    const auto size = nod_disc_size(disc);
    Require(size && nod_seek(disc, 0, SEEK_SET) == 0, "Could not read the GameCube disc.");
    Sha1 hash;
    while (m_done < size) {
      const auto n = static_cast<std::uint32_t>(std::min<std::uint64_t>(kChunk, size - m_done));
      Read(disc, m_chunk.data(), n);
      hash.Add(m_chunk.data(), n);
      Advance(Step::Disc, n, size);
    }
    m_progress.mismatch = hash.Finish() != kDiscSha1;
    m_report(m_progress);
    m_done = 0;
  }

  void Copy(NodHandle* file, const fs::path& path, const File& spec, const Bytes& table) {
    std::ofstream output;
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output.open(path, std::ios::binary);
    const Step step = spec.sha1 ? Step::Movies : Step::Archive;
    std::uint32_t at = 0;
    const auto write = [&](const std::uint8_t* data, std::uint32_t n) {
      output.write(reinterpret_cast<const char*>(data), n);
      at += n;
      Advance(step, n);
    };
    const auto copyTo = [&](std::uint32_t end) {
      while (at < end) {
        const auto n = std::min(kChunk, end - at);
        Read(file, m_chunk.data(), n);
        write(m_chunk.data(), n);
      }
    };
    if (step == Step::Archive) {
      // The input is already past the validated table. Seek over the excluded
      // bytes in the source, so they cannot reach even the temporary file.
      write(table.data(), kTableSize);
      copyTo(kSkip);
      constexpr auto resume = kSkip + kSkipSize;
      Require(nod_seek(file, resume, SEEK_SET) == resume, "Could not safely copy game data.");
      std::fill_n(m_chunk.begin(), kSkipSize, 0);
      write(m_chunk.data(), kSkipSize);
    }
    copyTo(spec.size);
    output.close();
  }

  void Verify(const fs::path& root, const File& spec, const Bytes& table, const std::vector<TreeArchive::Entry>& entries) {
    const auto path = root / spec.path;
    Require(fs::file_size(path) == spec.size, "An installed file has the wrong size.");
    std::ifstream input(path, std::ios::binary);
    const auto scan = [&](std::uint32_t length, auto consume) {
      while (length) {
        const auto n = std::min(kChunk, length);
        Require(bool(input.read(reinterpret_cast<char*>(m_chunk.data()), n)), "Cannot read the staged game files.");
        consume(n);
        Advance(Step::Verify, n);
        length -= n;
      }
    };
    if (spec.sha1) {
      Sha1 hash;
      scan(spec.size, [&](auto n) { hash.Add(m_chunk.data(), n); });
      Require(hash.Finish() == spec.sha1, "A movie failed its SHA-1 check. Try another disc image.");
      return;
    }
    scan(kTableSize, [&](auto) {
      Require(std::equal(table.begin(), table.end(), m_chunk.begin()), "The archive table changed.");
    });
    for (const auto& entry : entries) {
      std::uint32_t crc = 0;
      scan(entry.length, [&](auto n) {
        if (entry.IsPrivate())
          Require(std::all_of(m_chunk.begin(), m_chunk.begin() + n, [](auto b) { return b == 0; }), "Game data failed verification.");
        else
          crc = SDL_crc32(crc, m_chunk.data(), n);
      });
      Require(entry.IsPrivate() || crc == entry.dataCrc, "A game file failed its CRC-32 check. Try another disc image.");
    }
  }

public:
  Extraction(std::stop_token stop, const std::function<void(Progress)>& report) : m_stop(stop), m_report(report) {}

  void Run(const std::string& image, const fs::path& game) {
    CheckStop();
    constexpr auto wrongDisc = "Choose the European GameCube version of Vexx (GJXP51).";
    NodHandle* raw = nullptr;
    NodDiscOptions options{};
    options.preloader_threads = 2;
    Require(OpenDisc(image, options, &raw) == NOD_RESULT_OK, wrongDisc);
    Handle disc(raw, nod_free);
    NodDiscHeader header{};
    Require(nod_disc_header(disc.get(), &header) == NOD_RESULT_OK && Big32(header.gcn_magic) == 0xC2339F3D &&
                std::string_view(header.game_id, sizeof(header.game_id)) == GameDisc::kGameId, wrongDisc);

    Require(!fs::exists(game), "The game folder is incomplete. Move it aside before reinstalling. No files were replaced.");
    Require(fs::space(game.parent_path()).available >= kTotal, "Free at least 1.17 GB and try again.");
    Staging staging(game);
    CheckDisc(disc.get());
    raw = nullptr;
    Require(nod_disc_open_partition_kind(disc.get(), NOD_PARTITION_KIND_DATA, nullptr, &raw) == NOD_RESULT_OK,
            "The game partition could not be opened.");
    Handle partition(raw, nod_free);
    auto archive = OpenFile(partition.get(), kArchive);
    Bytes table(kTableSize);
    Read(archive.get(), table.data(), kTableSize);
    const auto entries = ReadTable(table);

    Copy(archive.get(), staging.path / kArchive.path, kArchive, table);
    fs::create_directories(staging.path / "Data" / "Videos");
    for (const auto& movie : kMovies) {
      auto file = OpenFile(partition.get(), movie);
      Copy(file.get(), staging.path / movie.path, movie, table);
    }
    m_done = 0;
    Verify(staging.path, kArchive, table, entries);
    for (const auto& movie : kMovies)
      Verify(staging.path, movie, table, entries);
    CheckStop();
    staging.Publish(game);
  }
};

// Every other disc: what the port reads from it is copied out, whatever the console. Of the movies of the PlayStation 2 and Xbox, that
// leaves out the trailers for other games. The names keep their folders and letters, so that GameDisc opens the folder as it opens the disc.

constexpr const char* kList = "files.txt"; // of an installed disc: a line with the size and the name of each file

std::string Small(std::string text) {
  for (char& c : text)
    c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
  return text;
}

bool IsNeeded(const std::string& name) {
  static constexpr std::array<std::string_view, 8> kNames = {"supertree0.tre", "supertree1.tre", "supertree2.tre", "stree0.tre",
                                                             "vexx/stree0.tre", "game.txt", "system.cnf", "data/sound/sound0.tre"};
  const std::string lower = Small(name);
  if (std::find(kNames.begin(), kNames.end(), lower) != kNames.end() || lower == "vexx/attract.pss")
    return true;
  if (!lower.starts_with("data/videos/"))
    return false;
  const std::string_view file = std::string_view(lower).substr(12);
  return file.ends_with(".thp") || ((file.ends_with(".pss") || file.ends_with(".xmv")) &&
                                    (file.starts_with("cine1-") || file.starts_with("cine2-") || file.starts_with("cine3-") ||
                                     file.starts_with("open-") || file.starts_with("attr-")));
}

// The port shows the movies of the European game, so where there is one of those, the American one is left out: cine1-ep.pss and
// not cine1-en.pss.
void LeaveOutNtsc(std::vector<GameDisc::FileName>& files) {
  std::vector<std::string> names;
  for (const auto& file : files)
    names.push_back(Small(file.name));
  std::erase_if(files, [&names](const GameDisc::FileName& file) {
    std::string name = Small(file.name);
    if (!name.ends_with("n.pss"))
      return false;
    name[name.size() - 5] = 'p';
    return std::find(names.begin(), names.end(), name) != names.end();
  });
}

// Where the private photo lies in an archive, and in the archives inside it: see TreeArchive::Entry. Only the file lists are read.
using Span = std::pair<std::uint32_t, std::uint32_t>; // where it begins, and how long it is

void FindPrivate(const TreeArchive::Reader& read, std::uint32_t start, std::uint32_t size, bool isLittle, int depth, std::vector<Span>& out) {
  const auto number = [&](const std::uint8_t* p) {
    return isLittle ? std::uint32_t{p[3]} << 24 | std::uint32_t{p[2]} << 16 | std::uint32_t{p[1]} << 8 | p[0] : Big32(p);
  };
  std::uint8_t head[4];
  if (size < 4 || !read(start, head, 4))
    return;
  const std::uint32_t count = number(head);
  if (count == 0 || count > (size - 4) / 16)
    return;
  Bytes table(std::size_t{count} * 16);
  if (!read(start + 4, table.data(), static_cast<std::uint32_t>(table.size())))
    return;
  std::vector<TreeArchive::Entry> entries;
  std::uint32_t last = 0;
  for (std::size_t i = 0; i < table.size(); i += 16) {
    const auto p = table.data() + i;
    const TreeArchive::Entry entry{number(p), number(p + 4), number(p + 8), number(p + 12)};
    if (entry.offset > size || entry.length > size - entry.offset || entry.nameCrc < std::exchange(last, entry.nameCrc))
      return; // not an archive
    entries.push_back(entry);
  }
  for (const auto& entry : entries)
    if (entry.IsPrivate())
      out.emplace_back(start + entry.offset, entry.length);
    else if (depth == 0)
      FindPrivate(read, start + entry.offset, entry.length, isLittle, depth + 1, out);
}

void CopyOther(const std::string& image, const fs::path& game, std::stop_token stop, const std::function<void(Progress)>& report) {
  std::string error;
  const auto disc = GameDisc::Open(image, error);
  if (!disc)
    throw std::runtime_error(error);
  std::vector<GameDisc::FileName> files = disc->ListFiles();
  std::erase_if(files, [](const GameDisc::FileName& file) { return !IsNeeded(file.name); });
  LeaveOutNtsc(files);
  std::uint64_t total = 0, done = 0;
  for (const auto& file : files)
    total += file.size;
  Require(total != 0, "This disc has none of the game's files.");
  Require(!fs::exists(game), "The game folder is incomplete. Move it aside before reinstalling. No files were replaced.");
  Require(fs::space(game.parent_path()).available >= total,
          ("Free at least " + std::to_string(total / 1000000000 + 1) + " GB and try again.").c_str());
  Staging staging(game);
  Progress progress{.step = Step::Archive, .extracting = true, .other = true};
  report(progress);
  Bytes chunk(kChunk);
  std::ofstream list;
  list.exceptions(std::ios::failbit | std::ios::badbit);
  list.open(staging.path / kList, std::ios::binary);
  std::vector<std::pair<fs::path, std::vector<Span>>> archives;
  for (const auto& file : files) {
    const auto source = disc->OpenFile(file.name);
    Require(source.has_value(), "Could not read the disc image. Check the file and try again.");
    const std::string lower = Small(file.name);
    std::vector<Span> blanks;
    if (lower.ends_with(".tre"))
      FindPrivate(source->read, 0, source->size, disc->MadeFor() != Console::GameCube, 0, blanks);
    const fs::path path = staging.path / fs::path(std::u8string(file.name.begin(), file.name.end()));
    fs::create_directories(path.parent_path());
    std::ofstream output;
    output.exceptions(std::ios::failbit | std::ios::badbit);
    output.open(path, std::ios::binary);
    progress.step = lower.ends_with(".thp") || lower.ends_with(".pss") || lower.ends_with(".xmv") ? Step::Movies : Step::Archive;
    for (std::uint32_t at = 0; at < source->size;) {
      if (stop.stop_requested())
        throw std::runtime_error("Setup canceled.");
      const std::uint32_t n = std::min(kChunk, source->size - at);
      Require(source->read(at, chunk.data(), n), "Could not read the disc image. Check the file and try again.");
      for (const auto& [from, length] : blanks) // zeros, so that the photo never reaches the computer's disk
        if (from < at + n && from + length > at)
          std::fill(chunk.begin() + (std::max(from, at) - at), chunk.begin() + (std::min(from + length, at + n) - at), 0);
      output.write(reinterpret_cast<const char*>(chunk.data()), n);
      at += n;
      done += n;
      if (const int percent = static_cast<int>(85 * done / total); percent != progress.percent) {
        progress.percent = percent;
        report(progress);
      }
    }
    output.close();
    list << source->size << ' ' << file.name << '\n';
    if (lower.ends_with(".tre"))
      archives.emplace_back(path, blanks);
  }
  list.close();

  // Check the copy: every file of the archives against its checksum. Those with zeros in them cannot match any more.
  progress.step = Step::Verify;
  std::size_t checkedFiles = 0;
  for (const auto& [path, blanks] : archives) {
    std::ifstream input(path, std::ios::binary);
    const auto read = [&input](std::uint32_t offset, void* out, std::uint32_t wanted) {
      input.clear();
      return input.seekg(offset) && input.read(static_cast<char*>(out), wanted);
    };
    const auto archive = TreeArchive::Open(read, static_cast<std::uint32_t>(fs::file_size(path)), error, disc->MadeFor());
    Require(archive.has_value(), "The copied game files cannot be opened. Try another disc image.");
    std::size_t checked = 0;
    for (const auto& entry : archive->Entries()) {
      if (stop.stop_requested())
        throw std::runtime_error("Setup canceled.");
      const bool isBlanked = std::any_of(blanks.begin(), blanks.end(), [&](const Span& blank) {
        return blank.first < entry.offset + entry.length && blank.first + blank.second > entry.offset;
      });
      Require(isBlanked || archive->Read(entry).has_value(), "A game file failed its CRC-32 check. Try another disc image.");
      const double part = (checkedFiles + static_cast<double>(++checked) / archive->Entries().size()) / archives.size();
      if (const int percent = 85 + static_cast<int>(15 * part); percent != progress.percent) {
        progress.percent = percent;
        report(progress);
      }
    }
    ++checkedFiles;
  }
  staging.Publish(game);
}

// Whether each file of the list is there, with its size
bool InstalledOther(const fs::path& game) {
  std::ifstream list(game / kList, std::ios::binary);
  std::uint64_t size = 0;
  std::string name;
  std::size_t count = 0;
  while (list >> size && list.get() == ' ' && std::getline(list, name)) {
    std::error_code problem;
    const fs::path path = game / fs::path(std::u8string(name.begin(), name.end()));
    if (!fs::is_regular_file(path, problem) || fs::file_size(path, problem) != size)
      return false;
    ++count;
  }
  return count != 0;
}
} // namespace

// TreeArchive deliberately hides the excluded entry, so read the raw table
// before any output. Sort by offset for sequential verification.
std::vector<TreeArchive::Entry> ReadTable(const Bytes& table) {
  constexpr auto invalid = "The game archive does not match the supported GJXP51 layout.";
  Require(table.size() == kTableSize && Big32(table.data()) == (kTableSize - 4) / 16, invalid);
  std::vector<TreeArchive::Entry> entries;
  for (std::size_t i = 4; i < table.size(); i += 16) {
    const auto p = table.data() + i;
    TreeArchive::Entry entry{Big32(p), Big32(p + 4), Big32(p + 8), Big32(p + 12)};
    Require(entries.empty() || entries.back().nameCrc <= entry.nameCrc, invalid);
    entries.push_back(entry);
  }
  std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
    return a.offset != b.offset ? a.offset < b.offset : a.length < b.length;
  });
  std::uint32_t pos = kTableSize;
  unsigned matches = 0;
  for (const auto& entry : entries) {
    Require(entry.offset == pos && entry.length <= kArchive.size - pos, invalid);
    if (entry.IsPrivate()) {
      Require(entry.offset == kSkip && entry.length == kSkipSize, invalid);
      ++matches;
    }
    pos += entry.length;
  }
  Require(pos == kArchive.size && matches == 1, invalid);
  return entries;
}

// Startup checks only metadata, the table, and the zeroed range. The full
// checksums were checked before publication and the game checks files on read.
bool Installed(const fs::path& game) {
  if (InstalledOther(game))
    return true;
  std::error_code ec;
  const auto present = [&](const File& file) {
    const auto path = game / file.path;
    return fs::is_regular_file(path, ec) && fs::file_size(path, ec) == file.size;
  };
  if (!present(kArchive) || !std::all_of(kMovies.begin(), kMovies.end(), present))
    return false;
  std::ifstream archive(game / kArchive.path, std::ios::binary);
  Bytes data(kTableSize);
  if (!archive.read(reinterpret_cast<char*>(data.data()), kTableSize))
    return false;
  try {
    ReadTable(data);
  } catch (const std::runtime_error&) {
    return false;
  }
  data.resize(kSkipSize);
  archive.seekg(kSkip);
  return archive.read(reinterpret_cast<char*>(data.data()), kSkipSize) &&
         std::all_of(data.begin(), data.end(), [](auto b) { return b == 0; });
}

std::string Install(const std::string& image, const fs::path& game, std::stop_token stop,
                    const std::function<void(Progress)>& report) {
  try {
    std::string error, description;
    bool isFolder = false;
    {
      const auto disc = GameDisc::Open(image, error); // only one disc can be open: closed again before anything else
      if (!disc)
        return error;
      description = disc->Description();
      std::error_code problem;
      isFolder = fs::is_directory(fs::path(std::u8string(image.begin(), image.end())), problem);
    }
    if (description.find("XXXX_123.45") != std::string::npos)
      return "This early PlayStation 2 version cannot be played: it lacks some of Vexx's animations.";
    if (!isFolder && description.find(GameDisc::kGameId) != std::string::npos)
      Extraction(stop, report).Run(image, game);
    else
      CopyOther(image, game, stop, report);
    return {};
  } catch (const fs::filesystem_error&) {
    return "Check the permissions and available space in Vexxed's data folder.";
  } catch (const std::ios_base::failure&) {
    return "Could not write game data. Check free space and permissions.";
  } catch (const std::exception& e) {
    return e.what();
  }
}

} // namespace vexxed::installer

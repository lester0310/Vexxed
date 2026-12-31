// No game data is needed for CTest. Passing a local GJXP51 RVZ explicitly
// also tests the complete transaction in a disposable directory.
#include "installer/installer.hpp"
#include "installer/release.hpp"
#include "installer/sha1.hpp"
#include "installer/sha1_portable.hpp"
#include "files/game_disc.hpp"
#include "files/tree_archive.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace vexxed::installer;
using Bytes = std::vector<std::uint8_t>;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void Word(Bytes& table, std::uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8)
    table.push_back(static_cast<std::uint8_t>(value >> shift));
}

static Bytes Table(std::uint32_t name, std::uint32_t crc, std::uint32_t offset = kSkip, std::uint32_t length = kSkipSize) {
  constexpr std::uint32_t count = (kTableSize - 4) / 16;
  Bytes table;
  Word(table, count);
  const auto add = [&](std::uint32_t start, std::uint32_t size, std::uint32_t key, std::uint32_t contents) {
    Word(table, start);
    Word(table, size);
    Word(table, key);
    Word(table, contents);
  };
  add(kTableSize, offset - kTableSize, 0, 0);
  add(offset, length, name, crc);
  auto pos = offset + length;
  for (std::uint32_t i = 2; i < count; ++i) {
    add(pos, i + 1 == count ? kArchive.size - pos : 1, 0x60000000 + i, 0);
    ++pos;
  }
  return table;
}

static bool Accepts(const Bytes& table) {
  try {
    ReadTable(table);
    return true;
  } catch (const std::runtime_error&) {
    return false;
  }
}

// An archive of made-up files, sorted by the checksums of their names. Each pair: that checksum and the contents.
static Bytes Archive(const std::vector<std::pair<std::uint32_t, Bytes>>& files) {
  Bytes out;
  Word(out, static_cast<std::uint32_t>(files.size()));
  std::uint32_t at = 4 + 16 * static_cast<std::uint32_t>(files.size());
  for (const auto& [name, contents] : files) {
    Word(out, at);
    Word(out, static_cast<std::uint32_t>(contents.size()));
    Word(out, name);
    Word(out, vexxed::Crc32(contents.data(), contents.size()));
    at += static_cast<std::uint32_t>(contents.size());
  }
  for (const auto& file : files)
    out.insert(out.end(), file.second.begin(), file.second.end());
  return out;
}

static Bytes Contents(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  return Bytes(std::istreambuf_iterator<char>(input), {});
}

// Another disc than the European GameCube one, here as a folder: only what the game reads is copied, and what is where the private
// photo lies, also in an archive inside, is zeroed.
static void OtherDisc(const fs::path& root) {
  const auto disc = root / "disc", game = root / "other" / "game";
  fs::create_directories(disc / "Data" / "Videos");
  fs::create_directories(game.parent_path());
  constexpr std::uint32_t kPrivate = 0x56531A03;
  const Bytes secret(8, 'S'), kept = {'a', 'b', 'c'};
  const Bytes archive = Archive({{1, kept}, {2, Archive({{kPrivate, secret}})}, {kPrivate, secret}});
  std::ofstream(disc / "supertree0.tre", std::ios::binary).write(reinterpret_cast<const char*>(archive.data()), std::streamsize(archive.size()));
  std::ofstream(disc / "Data" / "Videos" / "a.thp") << "movie";
  std::ofstream(disc / "other.bin") << "not needed";
  const auto name = disc.u8string();
  const auto problem = Install(std::string(name.begin(), name.end()), game, {}, [](Progress p) { CHECK(!p.ps2Prototype); });
  if (!problem.empty())
    std::fprintf(stderr, "%s\n", problem.c_str());
  CHECK(problem.empty() && Installed(game));
  CHECK(fs::exists(game / "Data" / "Videos" / "a.thp") && !fs::exists(game / "other.bin"));
  const Bytes copy = Contents(game / "supertree0.tre");
  CHECK(copy.size() == archive.size() && std::search(copy.begin(), copy.end(), kept.begin(), kept.end()) != copy.end());
  CHECK(std::search(copy.begin(), copy.end(), secret.begin(), secret.end()) == copy.end());
  fs::remove(game / "Data" / "Videos" / "a.thp");
  CHECK(!Installed(game));
}

static std::string Portable(const Bytes& data, std::size_t step) {
  PortableSha1 sha;
  for (std::size_t at = 0; at < data.size(); at += step)
    sha.Add(data.data() + at, std::min(step, data.size() - at));
  std::string text;
  for (const std::uint8_t byte : sha.Finish()) {
    char hex[3];
    std::snprintf(hex, sizeof(hex), "%02x", byte);
    text += hex;
  }
  return text;
}

// The one for Android must agree with that of the system, also where the padding needs another block.
static void TestPortableSha1() {
  const std::string two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  CHECK(Portable({}, 1) == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
  CHECK(Portable({'a', 'b', 'c'}, 3) == "a9993e364706816aba3e25717850c26c9cd0d89d");
  CHECK(Portable(Bytes(two.begin(), two.end()), 5) == "84983e441c3bd26ebaae4aa1f95129e5e54670f1");
  CHECK(Portable(Bytes(1000000, 'a'), 4097) == "34aa973cd4c4daa4f61eeb2bdbad27316534016f");
  for (std::size_t size = 1; size < 200; ++size) {
    Bytes data;
    for (std::size_t i = 0; i < size; ++i)
      data.push_back(static_cast<std::uint8_t>(i * 37 + size));
    Sha1 system;
    system.Add(data.data(), static_cast<std::uint32_t>(size));
    CHECK(Portable(data, size) == Portable(data, 7) && Portable(data, 64) == system.Finish());
  }
}

int main(int argc, char** argv) {
  TestPortableSha1();
  Sha1 sha;
  std::uint8_t abc[] = {'a', 'b', 'c'};
  sha.Add(abc, 1);
  sha.Add(abc + 1, 2);
  CHECK(sha.Finish() == "a9993e364706816aba3e25717850c26c9cd0d89d");

  CHECK(Accepts(Table(0x56531A03, 0)));
  CHECK(Accepts(Table(1, 0x5A83176A)));
  CHECK(!Accepts(Table(1, 2)));
  CHECK(!Accepts(Table(0x56531A03, 0, kSkip + 1)));
  CHECK(!Accepts(Table(1, 0x5A83176A, kSkip, kSkipSize - 1)));
  auto table = Table(0x56531A03, 0x5A83176A);
  CHECK(Accepts(table));
  std::copy_n(table.begin() + 32, 4, table.begin() + 48);
  CHECK(!Accepts(table)); // second matching entry
  table.pop_back();
  CHECK(!Accepts(table));

  const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto root = fs::temp_directory_path() / ("vexxed-setup-" + std::to_string(now));
  if (!fs::create_directory(root))
    return 1;
  const auto data = root / u8"Zo\u00eb";
  const auto game = data / "game", partial = data / "game.partial";
  fs::create_directories(data / "saves");
  std::ofstream(data / "saves" / "test") << "keep";
  std::ofstream(data / "settings.txt") << "keep";
  std::ofstream(data / "game.partial") << "keep";
  fs::create_directories(game);
  std::ofstream(game / kArchive.path) << "incomplete";
  CHECK(!Installed(game));
  const auto ignore = [](Progress) {};
  CHECK(!Install("missing.rvz", game, {}, ignore).empty());
  CHECK(fs::file_size(game / kArchive.path) == 10);
  CHECK(fs::file_size(partial) == 4);
  fs::remove_all(game);
  fs::remove(partial);
  CHECK(!Installed(game));

  // A disc of another region without the game's files leaves nothing behind.
  const auto image = root / "wrong.iso";
  std::ofstream iso(image, std::ios::binary);
  iso << "GJXE51";
  iso.seekp(28);
  iso.write("\xC2\x33\x9F\x3D", 4);
  iso.seekp(0x9000);
  iso.put(0);
  iso.close();
  const auto utf8 = image.u8string();
  CHECK(!Install(std::string(utf8.begin(), utf8.end()), game, {}, [](Progress) { CHECK(false); }).empty());
  CHECK(!fs::exists(game) && !fs::exists(partial));
  OtherDisc(root);

  if (argc == 3 && std::string_view(argv[1]) == "--ps2-prototype") {
    bool warned = false, verified = false;
    const auto problem = Install(argv[2], game, {}, [&](Progress p) {
      warned |= p.ps2Prototype;
      verified |= p.step == Step::Verify && warned;
    });
    if (!problem.empty())
      std::fprintf(stderr, "%s\n", problem.c_str());
    CHECK(problem.empty() && warned && verified && Installed(game) && !fs::exists(partial));
    std::string error;
    const auto folder = game.u8string();
    auto disc = vexxed::GameDisc::Open(std::string(folder.begin(), folder.end()), error);
    CHECK(disc && disc->IsPs2Prototype());
    auto archive = disc ? disc->OpenArchive(error) : std::nullopt;
    CHECK(archive && archive->IsPs2Prototype());
  }

  if (argc == 2) {
    std::stop_source cancel;
    CHECK(!Install(argv[1], game, cancel.get_token(), [&](Progress p) {
      if (p.step == Step::Archive)
        cancel.request_stop();
    }).empty());
    CHECK(cancel.stop_requested() && !fs::exists(game) && !fs::exists(partial));

    int previous = 0;
    const auto problem = Install(argv[1], game, {}, [&](Progress p) {
      CHECK(!p.mismatch && p.percent >= previous && p.percent <= 100);
      previous = p.percent;
    });
    if (!problem.empty())
      std::fprintf(stderr, "%s\n", problem.c_str());
    CHECK(problem.empty() && previous == 100 && Installed(game) && !fs::exists(partial));
    if (Installed(game)) {
      CHECK(!Install(argv[1], game, {}, ignore).empty());
      CHECK(Installed(game));
      fs::remove(game / kMovies.front().path);
      CHECK(!Installed(game));
    }
  }
  CHECK(fs::file_size(data / "saves" / "test") == 4);
  CHECK(fs::file_size(data / "settings.txt") == 4);
  fs::remove_all(root);
  return failures ? 1 : 0;
}

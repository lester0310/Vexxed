// Tests of loose-file mod discovery, path safety, and GameFiles overlay priority.
#include "files/game_files.hpp"
#include "files/mods.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

using namespace vexxed;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void WriteBytes(const fs::path& path, const std::string& content) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out << content;
}

static std::vector<std::uint8_t> MakeArchive(const std::string& name, const std::string& content) {
  std::vector<std::uint8_t> data;
  const auto push32 = [&](std::uint32_t v) {
    data.push_back(static_cast<std::uint8_t>(v >> 24));
    data.push_back(static_cast<std::uint8_t>(v >> 16));
    data.push_back(static_cast<std::uint8_t>(v >> 8));
    data.push_back(static_cast<std::uint8_t>(v));
  };
  push32(1);
  push32(20);
  push32(static_cast<std::uint32_t>(content.size()));
  const std::string clean = CleanFileName(name);
  push32(Crc32(clean.data(), clean.size()));
  push32(Crc32(content.data(), content.size()));
  data.insert(data.end(), content.begin(), content.end());
  return data;
}

static std::string ToStr(const std::optional<std::vector<std::uint8_t>>& bytes) {
  return bytes ? std::string(bytes->begin(), bytes->end()) : std::string();
}

int main() {
  const fs::path temp = fs::temp_directory_path() / "vexxed_mods_test";
  std::error_code ec;
  fs::remove_all(temp, ec);

  // Path safety checks
  CHECK(ResolveModPath(temp, "data\\textures\\Test.TGA").has_value());
  CHECK(ResolveModPath(temp, "data/textures/test.tgax").has_value());
  CHECK(!ResolveModPath(temp, "").has_value());
  CHECK(!ResolveModPath(temp, "..\\secret.txt").has_value());
  CHECK(!ResolveModPath(temp, "data\\..\\secret.txt").has_value());
  CHECK(!ResolveModPath(temp, "C:\\windows\\win.ini").has_value());
  CHECK(!ResolveModPath(temp, "\\abs\\file.bin").has_value());

  // Set up mods directory
  const fs::path modsDir = temp / "mods";
  const fs::path modA = modsDir / "01-base";
  const fs::path modB = modsDir / "02-override";
  const fs::path modOff = modsDir / "03-disabled";
  WriteBytes(modA / "mod.txt", "name Base Mod\nauthor Tester\ndescription First\nenabled true\n");
  WriteBytes(modA / "data/test.txt", "from-mod-a");
  WriteBytes(modA / "data/new.txt", "brand-new");
  WriteBytes(modB / "data/test.txt", "from-mod-b");
  WriteBytes(modOff / "mod.txt", "name Disabled\nenabled false\n");
  WriteBytes(modOff / "data/test.txt", "should-not-load");

  const auto found = DiscoverMods(modsDir);
  CHECK(found.size() == 2);
  if (found.size() == 2) {
    CHECK(found[0].name == "Base Mod" && found[0].author == "Tester" && found[0].description == "First");
    CHECK(found[1].name == "02-override");
  }

  // The order that the player has chosen, and mods that are off
  auto all = ListMods(modsDir);
  CHECK(all.size() == 3 && all[0].name == "Base Mod" && all[2].name == "Disabled");
  std::string problem;
  std::swap(all[0], all[2]);
  CHECK(SaveModOrder(modsDir, all, problem));
  WriteBytes(modsDir / "00-new" / "data/x.txt", "new");
  WriteBytes(modsDir / ".hidden" / "data/x.txt", "hidden");
  all = ListMods(modsDir);
  CHECK(all.size() == 4 && all[0].name == "Disabled" && all[1].name == "02-override" && all[2].name == "Base Mod" && all[3].name == "00-new");
  CHECK(SetModEnabled(all[0], true, problem) && all[0].enabled && DiscoverMods(modsDir).size() == 4);
  WriteBytes(modA / "mod.txt", "\xEF\xBB\xBFname Base Mod\r\n# a comment\r\nEnabled yes\r\nauthor Tester");
  CHECK(SetModEnabled(all[2], false, problem) && !ReadModInfo(modA).enabled && ReadModInfo(modA).name == "Base Mod" && ReadModInfo(modA).author == "Tester");
  std::ifstream written(modA / "mod.txt", std::ios::binary);
  const std::string text{std::istreambuf_iterator<char>(written), {}};
  CHECK(text == "name Base Mod\n# a comment\nauthor Tester\nenabled false\n");

  // Open minimal archive and layer mods on top
  const std::vector<std::uint8_t> archiveData = MakeArchive("data\\test.txt", "from-disc");
  std::string error;
  auto archive = TreeArchive::Open(
      [&](std::uint32_t offset, void* out, std::uint32_t size) {
        if (offset + size > archiveData.size())
          return false;
        std::copy_n(archiveData.data() + offset, size, static_cast<std::uint8_t*>(out));
        return true;
      },
      static_cast<std::uint32_t>(archiveData.size()), error);
  CHECK(archive.has_value());
  GameFiles files(std::move(*archive));
  CHECK(files.Has("data\\test.txt"));
  CHECK(ToStr(files.Read("data\\test.txt", error)) == "from-disc");
  CHECK(!files.Has("data\\new.txt"));

  files.AddModFolder(modA);
  CHECK(ToStr(files.Read("data\\test.txt", error)) == "from-mod-a");
  CHECK(files.Has("data\\new.txt"));
  CHECK(ToStr(files.Read("data/new.txt", error)) == "brand-new");

  files.AddModFolder(modB);
  CHECK(ToStr(files.Read("data\\test.txt", error)) == "from-mod-b");

  fs::remove_all(temp, ec);
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}

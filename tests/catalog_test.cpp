#include "tools/catalog.hpp"
#include "tools/discovery.hpp"
#include "tool_samples.hpp"

#include <algorithm>
#include <cstdio>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static void TestCategories() {
  const CatalogItem vexx("Data/Actors/JINX/jinx_model.atf");
  CHECK(vexx.category == Category::Vexx && vexx.label == "Vexx");
  CHECK(vexx.name == "data\\actors\\jinx\\jinx_model.atf" && vexx.Matches("ACTORS/jinx") && vexx.Matches("VeXx"));
  CHECK(vexx.Matches("") && !vexx.Matches("missing"));
  CHECK(CatalogItem("data/actors/creatures_main_characters/a.atf").category == Category::MainCharacters);
  CHECK(CatalogItem("data/actors/creatures/a.atf").category == Category::Enemies);
  CHECK(CatalogItem("data/actors/creatures_boss_characters/a.atf").category == Category::Bosses);
  CHECK(CatalogItem("data/actors/cinema_actors/a.atf").category == Category::MovieCharacters);
  CHECK(CatalogItem("data/actors/creatures_more/a.atf").category == Category::Objects);
  CHECK(CatalogItem("data/actors/platforms/a.mtf").category == Category::Objects);
  CHECK(CatalogItem("data/particle/a.mtf").category == Category::OtherModels);
  CHECK(CatalogItem("data/levels/world1/a.mtf").category == Category::OtherModels);
  for (int i = 1; i <= 6; ++i) {
    const CatalogItem level("data/levels/world" + std::to_string(i) + "/a.atr");
    CHECK(level.category == Category::Worlds && level.world == i && level.label == "a.atr");
  }
  for (const char* folder : {"world10", "world7", "huds", "frontend", "multiplayer", "unknown"})
    CHECK(CatalogItem(std::string("data/levels/") + folder + "/a.atr").category == Category::OtherLevels);
}

static void TestScan() {
  auto files = samples::Files();
  const auto catalog = Catalog::Read(files);
  CHECK(catalog.items.size() == 5 && catalog.animations.size() == 5);
  CHECK(ListLevels(files, "world2").size() == 1);
  const auto character = std::find_if(catalog.items.begin(), catalog.items.end(), [](const auto& item) { return item.label == "one.atf"; });
  CHECK(character != catalog.items.end());
  if (character == catalog.items.end())
    return;
  CHECK(character->bones == 1 && character->error.empty());
  CHECK(character->vertices == 3 && character->triangles == 1 && character->textures.empty());
  const auto matches = catalog.AnimationsFor(*character);
  CHECK(matches.preferred.size() == 2 && matches.other.size() == 1);
  if (matches.preferred.size() == 2 && matches.other.size() == 1) {
    CHECK(catalog.animations[matches.preferred[0]].name.ends_with("\\animations\\idle.anm"));
    const auto& shared = catalog.animations[matches.preferred[1]];
    CHECK(shared.name == "data\\shared\\turn.anm" && shared.frames == 1 && shared.framesPerSecond == 30);
    CHECK(catalog.types.at(character->name).at(shared.name).file == "data\\face.msf");
    CHECK(catalog.animations[matches.other[0]].name.ends_with("\\test2\\idle.anm"));
  }
  for (const auto& item : catalog.items) {
    CHECK(item.error.empty() != item.label.starts_with("broken"));
    if (item.label == "stage.atr")
      CHECK(item.objects == 1 && item.world == 2 && item.triangles == 1 && item.vertices == 3 && item.missingObjects == 0);
    if (!item.bones)
      CHECK(catalog.AnimationsFor(item).preferred.empty() && catalog.AnimationsFor(item).other.empty());
  }
  for (const auto& clip : catalog.animations)
    CHECK(clip.error.empty() != clip.name.ends_with("broken.anm"));
  auto incomplete = samples::Files(false);
  const auto partial = Catalog::Read(incomplete);
  const auto stage = std::find_if(partial.items.begin(), partial.items.end(), [](const auto& item) { return item.label == "stage.atr"; });
  CHECK(stage != partial.items.end());
  if (stage != partial.items.end()) {
    CHECK(stage->error.empty() && stage->objects == 1 && stage->missingObjects == 1);
    CHECK(stage->triangles == 0 && stage->warning.find("one.atf") != std::string::npos);
  }
  std::stop_source stop;
  stop.request_stop();
  CHECK(Catalog::Read(files, stop.get_token()).items.empty());

  // Prototype/preview disc without tempfiles.txt and without the boss listed in game.txt:
  // GameFiles must still recover the boss from precache lists (*PF) and compiled texts (\x01atr).
  {
    TreeArchive archive;
    const auto add = [&](const std::string& name, const Bytes& bytes) {
      archive.Add(name, [bytes](std::uint32_t at, void* out, std::uint32_t size) {
        if (at > bytes.size() || size > bytes.size() - at)
          return false;
        std::memcpy(out, bytes.data() + at, size);
        return true;
      }, static_cast<std::uint32_t>(bytes.size()));
    };
    const std::string yabu = "data\\actors\\creatures_boss_characters\\yabu\\yabu-in-game_model.atf";
    add(yabu, samples::Character());
    add("data\\precachelists\\autolists\\boss.pcl", Text("*PF = \r\n{\r\n\t*PR = \"y:\\" + yabu + "\"\r\n}\r\n"));
    GameFiles proto(std::move(archive));
    const auto protoCatalog = Catalog::Read(proto);
    const auto found = std::find_if(protoCatalog.items.begin(), protoCatalog.items.end(),
                                    [&](const auto& item) { return item.name == yabu; });
    CHECK(found != protoCatalog.items.end() && found->category == Category::Bosses);
  }
}

int main() {
  TestCategories();
  TestScan();
  return failures ? 1 : 0;
}

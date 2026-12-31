// Tests of the worlds that players have made: the mods that have one, their saved games, and the page that shows them. And of the mods
// that only have the changes to a level of the game.
#include "files/custom_worlds.hpp"
#include "files/level_changes.hpp"
#include "files/tree_archive.hpp"
#include "link_builder.hpp"
#include "game/hub.hpp"
#include "menu/mods_page.hpp"
#include "menu/saved_games.hpp"
#include "menu/worlds_page.hpp"
#include "mods/mod_library.hpp"
#include "video/flying_camera.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace vexxed;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static fs::path temp;
static const std::string kHearts = "data\\history\\hearts.hst", kGame = "data\\history\\game.hst", kOptions = "data\\history\\options.hst";

static void Write(const fs::path& path, const std::string& content) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << content;
}
static void Write(const fs::path& path, const TextDocument& document) {
  const auto bytes = document.Write();
  Write(path, std::string(bytes.begin(), bytes.end()));
}

static TextNode Object(int id, const std::string& type, std::vector<TextNode> settings = {}, double x = 0) {
  TextNode node = TextNode::Group("ACTOR", {TextNode::Whole("ID", id, 1), TextNode::Words("NAME", "Thing " + std::to_string(id), 1), TextNode::Floats("POS", {x, 0, 0}, 1)}, 0);
  node.head = 0x40 | TextNode::kNamedGroup;
  node.text = "Y:\\data\\actors\\" + type;
  if (!settings.empty())
    node.parts.push_back(TextNode::Group("ACTOR_VARIABLES", std::move(settings), 1));
  return node;
}
static TextNode Heart(int id, int item) { return Object(id, "heart.atr", {TextNode::Words("A_HIF", "$\\Data\\History\\Hearts.hst", 2), TextNode::Whole("A_HII", item, 2)}); }

static void MakeWorld(const fs::path& mod, const std::string& name, const std::string& title, std::vector<TextNode> objects) {
  const fs::path folder = mod / "data" / "levels" / "custom" / name;
  Write(folder / (name + ".atr"), TextDocument{"atr", {title.empty() ? Object(1, "a.atr") : Object(1, "a.atr", {TextNode::Words(kTitleVariable, title, 2)})}});
  Write(folder / (name + ".ati"), TextDocument{"ati", std::move(objects)});
}

static void TestWorlds(GameFiles& files) {
  const fs::path weak = temp / "worlds" / "a", strong = temp / "worlds" / "b";
  Write(weak / "mod.txt", "name A\nauthor Someone\ndescription Two worlds\n");
  Write(strong / "mod.txt", "name B\n");
  std::vector<TextNode> many{Heart(1, 9), Heart(2, 12), Object(3, "heart.atr")};
  for (int i = 0; i < kShardsForHeart; ++i)
    many.push_back(Object(10 + i, "pickups\\shards.atr"));
  MakeWorld(weak, "first-world", "", many);
  MakeWorld(weak, "both", "Weak", {});
  MakeWorld(strong, "both", "Strong", {Heart(1, 30)});
  Write(strong / "data/levels/custom/empty/readme.txt", "no level");
  files.SetModFolders({weak, strong});
  const auto worlds = FindCustomWorlds(files);
  CHECK(worlds.size() == 2);
  if (worlds.size() != 2)
    return;
  CHECK(worlds[0].title == "First world" && worlds[0].author == "Someone" && worlds[0].description == "Two worlds");
  CHECK((worlds[0].hearts == std::set<int>{9, kShardHeart, 12}));
  CHECK(worlds[1].title == "Strong" && worlds[1].author.empty() && worlds[1].hearts == std::set<int>{30});
  CHECK(IsCustomWorld(worlds[0].level) && CustomWorldKey(worlds[0].level) == "first-world" && !IsCustomWorld("data\\levels\\hub\\hub.atr"));

  Hub hub; // the first world, so that the links of the shards choose their heart; and no heart to take away
  LevelLinks::SavedValues saved{{{kGame, 52}, 10}, {{kGame, 56}, 9}};
  hub.Prepare(worlds[0].level, saved);
  CHECK(saved.at({kGame, 52}) == 1 && saved.at({kGame, 56}) == 0);
  files.SetModFolders({});
}

static std::map<std::string, SavedValueList> Lists() {
  const auto read = [](const std::string& text) { return ParseSavedValues({text.begin(), text.end()}); };
  return {{kHearts, read("*Key = 9\n*Value = \"First (save)\"\n*Key = 12\n*Value = \"Second (save)\"\n")},
          {kGame, read("*Key = 1\n*Value = \"Lives (save) <4>\"\n*Key = 2\n*Value = \"Health (save) <7>\"\n*Key = 52\n*Value = \"World (save) <10>\"\n")},
          {kOptions, read("*Key=7\n*Value=\"Volume <2600>\"\n")}};
}

static std::uint32_t Ask(SavedGames& games, int action, SavedGames::Values& values) {
  const auto links = ReadLinks(Group("actor", {LinkOf(Cause("Setup"), {Event("MemU.", {Value("a", action), Words("fnam", "game0")})})}));
  const auto answer = games.Handle(links.All().at(0).events.at(0).parameters, values);
  return answer ? answer->result : 99;
}

static std::string ReadAll(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

static void TestSaves(const fs::path& folder) {
  constexpr int kSave = 0, kLoad = 1, kDelete = 2;
  SavedGames games(Lists(), folder);
  auto campaign = games.FirstValues();
  campaign[{kHearts, 12}] = 0;
  campaign[{kHearts, 9}] = 1;
  campaign[{kHearts, 150}] = 1; // of a mod
  campaign[{kGame, 1}] = 2;
  CHECK(Ask(games, kSave, campaign) == SavedGames::kWorked);
  const std::string before = folder.empty() ? "" : ReadAll(folder / "game0.txt");
  campaign[{kGame, 52}] = 5; // not saved yet

  auto world = games.EnterWorld("bob", campaign);
  CHECK(games.World() == "bob" && world.at({kHearts, 9}) == 0 && world.at({kGame, 1}) == 4 && world.at({kHearts, 150}) == 0);
  world[{kHearts, 12}] = 1;
  world[{kGame, 1}] = 1;
  world[{kOptions, 7}] = 1300;
  world[{"data\\levels\\custom\\bob\\bob.atr", 3}] = 1;
  CHECK(games.SaveWorld(world) && games.CountWorldHearts("bob", {9, 12}) == 1 && games.CountWorldHearts("other", {9, 12}) == 0);
  // Nothing that the links of the menus ask for gets to the campaign.
  auto asked = world;
  CHECK(Ask(games, kSave, asked) == SavedGames::kWorked && Ask(games, kLoad, asked) != SavedGames::kWorked && Ask(games, kDelete, asked) != SavedGames::kWorked);
  if (!folder.empty())
    CHECK(ReadAll(folder / "game0.txt") == before && fs::exists(folder / "worlds" / "bob.txt"));

  auto back = games.LeaveWorld(world);
  CHECK(games.World().empty() && back.at({kHearts, 9}) == 1 && back.at({kHearts, 12}) == 0 && back.at({kGame, 1}) == 2 && back.at({kGame, 52}) == 5);
  CHECK(back.at({kOptions, 7}) == 1300 && back.at({"data\\levels\\custom\\bob\\bob.atr", 3}) == 0 && back.at({kHearts, 150}) == 1);
  CHECK(games.LeaveWorld(back) == back && !games.SaveWorld(back));

  world = games.EnterWorld("bob", back); // what he had there, with new lives
  CHECK(world.at({kHearts, 12}) == 1 && world.at({kGame, 1}) == 4 && world.at({kGame, 2}) == 7 && world.at({kOptions, 7}) == 1300);
  world = games.EnterWorld("other", world); // from one to another
  CHECK(world.at({kHearts, 12}) == 0 && games.LeaveWorld(world).at({kGame, 52}) == 5);
  games.EraseWorld("bob");
  CHECK(games.CountWorldHearts("bob", {9, 12}) == 0);

  auto loaded = games.FirstValues();
  CHECK(Ask(games, kLoad, loaded) == SavedGames::kWorked && loaded.at({kHearts, 9}) == 1 && loaded.at({kHearts, 150}) == 1 && loaded.at({kGame, 1}) == 2);
}

static void TestPage() {
  using namespace MenuButton;
  std::vector<CustomWorld> worlds;
  int found = 1, erased = 0;
  std::string played;
  WorldsPage page({[&] { return worlds; }, [&](const CustomWorld&) { return found; }, [&](const CustomWorld& world) { played = world.level; },
                   [&](const CustomWorld&) { ++erased; found = 0; }});
  const auto press = [&](std::uint32_t button) {
    page.Update(0.1f, {});
    LevelLinks::Buttons buttons;
    buttons.held = buttons.pressed = button;
    return page.Update(0.1f, buttons);
  };
  bool isNote = false;
  CHECK(page.RowCount() == 0 && !page.Explanation(2, isNote).empty() && !press(kA).closed && press(kB).closed);
  worlds = {{"one", "One", "", "", {9}}, {"two", "Two", "Me", "Nice", {9, 10}}};
  page.Refresh();
  CHECK(page.RowCount() == 2 && page.RowAt(0).value == "1 / 1" && page.RowAt(1).value == "1 / 2");
  CHECK(page.Explanation(2, isNote).find("all the hearts") != std::string::npos);
  page.FocusOn("two");
  CHECK(page.Focus() == 1 && page.Explanation(2, isNote) == "Nice - by Me" && !isNote);
  for (const int language : {2, 3, 4, 6, 7})
    CHECK(!WorldsTitle(language).empty() && !EraseHint(language).empty() && page.Explanation(language, isNote).find_first_of("&%") == std::string::npos);
  CHECK(press(kX).changed && page.Explanation(2, isNote).find("Two") != std::string::npos && isNote && erased == 0);
  CHECK(!press(kB).closed && erased == 0); // no
  press(kX);
  press(kX);
  CHECK(erased == 1 && page.RowAt(1).value == "0 / 2" && page.Focus() == 1);
  CHECK(press(kDown).moved && page.Focus() == 0 && press(kUp).moved && page.Focus() == 1);
  CHECK(press(kA).closed && played == "two");
}

static std::string Changes(const std::vector<std::uint8_t>& original, nlohmann::json changed, nlohmann::json removed = nlohmann::json::array(),
                           nlohmann::json added = nlohmann::json::array()) {
  return nlohmann::json{{"original", Crc32(original.data(), original.size())}, {"changed", std::move(changed)}, {"removed", std::move(removed)}, {"added", std::move(added)}}.dump();
}
// Always a list. Visual Studio takes braces around one value as the value itself.
static nlohmann::json List(nlohmann::json::initializer_list_t values) { return nlohmann::json::array(values); }
static nlohmann::json Moved(int entry, const TextNode& from, const TextNode& to) {
  return {{"entry", entry}, {"id", entry}, {"name", "Jar " + std::to_string(entry)}, {"changes", CompareNodes(from, to)}};
}

static void TestChanges(GameFiles& files, const std::vector<std::uint8_t>& original) {
  const auto x = [](const TextDocument& list, std::size_t entry) { return list.parts.at(entry).Find("pos")->Number(); };
  const TextNode zero = Object(1, "a.atr"), one = Object(2, "b.atr");
  const TextNode added = Object(50, "new.atr");
  const fs::path mods = temp / "changes", place = "data/levels/a/a.ati.changes";
  Write(mods / "1" / "mod.txt", "name Weak\n");
  Write(mods / "2" / "mod.txt", "name Strong\n");
  Write(mods / "1" / place, Changes(original, {Moved(0, zero, Object(1, "a.atr", {}, 5)), Moved(1, one, Object(2, "b.atr", {}, 6))}, nlohmann::json::array(), List({WriteNode(added)})));
  Write(mods / "2" / place, Changes(original, List({Moved(0, zero, Object(1, "a.atr", {}, 7))}), nlohmann::json::array(), List({WriteNode(added)})));
  files.SetModFolders({mods / "1", mods / "2"});
  std::string error;
  auto data = files.Read("data\\levels\\a\\a.ati", error);
  auto list = data ? TextDocument::Read(*data, error) : std::nullopt;
  CHECK(list && list->parts.size() == 4);
  if (!list || list->parts.size() != 4)
    return;
  CHECK(x(*list, 0) == 7 && x(*list, 1) == 6); // the stronger one counts, and the other change stays
  CHECK(list->parts[2].Find("id")->Number() != list->parts[3].Find("id")->Number());

  ModLibrary library(mods, {});
  CHECK(library.Clashes().size() == 1);
  if (library.Clashes().size() == 1) {
    const LevelClash clash = library.Clashes()[0];
    CHECK(library.Mods()[clash.stronger].name == "Strong" && library.Mods()[clash.weaker].name == "Weak" && clash.object == "Jar 0");
    ModsPage page(library, {});
    LevelLinks::Buttons down;
    down.held = down.pressed = MenuButton::kDown;
    for (std::size_t i = 0; i < page.FirstMod(); ++i) {
      page.Update(0.1f, {});
      page.Update(0.1f, down);
    }
    bool isNote = false;
    const std::string text = page.Explanation(2, isNote);
    CHECK(isNote && text.find("Weak") != std::string::npos && text.find("Jar 0") != std::string::npos);
    for (const int language : {3, 4, 6, 7})
      CHECK(page.Explanation(language, isNote).find_first_of("&%") == std::string::npos);
  }
  library.SetEnabled(0, false);
  CHECK(library.Clashes().empty());

  Write(mods / "2" / place, "{\"original\": 5"); // damaged: only the other one counts
  data = files.Read("data\\levels\\a\\a.ati", error);
  list = data ? TextDocument::Read(*data, error) : std::nullopt;
  CHECK(list && x(*list, 0) == 5);
  Write(mods / "1" / place, Changes({1, 2, 3}, nlohmann::json::array())); // of another version of the game
  CHECK(files.Read("data\\levels\\a\\a.ati", error) == original);
  Write(mods / "1" / place, Changes(original, nlohmann::json::array(), List({{{"entry", 0}, {"id", 1}, {"name", "Jar"}}})));
  data = files.Read("data\\levels\\a\\a.ati", error);
  list = data ? TextDocument::Read(*data, error) : std::nullopt;
  CHECK(list && list->parts.size() == 1 && list->parts[0].Find("id")->Number() == 2);
}

// An archive with one file, see files/tree_archive.hpp
static std::vector<std::uint8_t> MakeArchive(const std::string& name, const std::vector<std::uint8_t>& content) {
  std::vector<std::uint8_t> data;
  for (const std::uint32_t value : {std::uint32_t{1}, std::uint32_t{20}, static_cast<std::uint32_t>(content.size()), Crc32(name.data(), name.size()), Crc32(content.data(), content.size())})
    for (int shift = 24; shift >= 0; shift -= 8)
      data.push_back(static_cast<std::uint8_t>(value >> shift));
  data.insert(data.end(), content.begin(), content.end());
  return data;
}

int main() {
  temp = fs::temp_directory_path() / "vexxed_worlds_test";
  fs::remove_all(temp);
  const auto original = TextDocument{"ati", {Object(1, "a.atr"), Object(2, "b.atr")}}.Write();
  const auto bytes = MakeArchive("data\\levels\\a\\a.ati", original);
  std::string error;
  auto archive = TreeArchive::Open(
      [&](std::uint32_t offset, void* out, std::uint32_t size) {
        if (offset + size > bytes.size())
          return false;
        std::copy_n(bytes.data() + offset, size, static_cast<std::uint8_t*>(out));
        return true;
      },
      static_cast<std::uint32_t>(bytes.size()), error);
  CHECK(archive);
  if (archive) {
    GameFiles files(std::move(*archive));
    TestWorlds(files);
    TestChanges(files, original);
  }
  TestSaves({});
  TestSaves(temp / "saves");
  TestPage();
  fs::remove_all(temp);
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}

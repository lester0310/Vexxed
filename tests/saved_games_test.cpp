// Tests of the saved games: what the menus ask for, and files that are damaged.
#include "menu/saved_games.hpp"
#include "link_builder.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>

using namespace vexxed;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

static const std::string kCard = "data\\history\\memoryunit.hst", kHearts = "data\\history\\hearts.hst", kGame = "data\\history\\game.hst",
                         kOptions = "data\\history\\options.hst";

static SavedValueList ReadList(const std::string& text) { return ParseSavedValues({text.begin(), text.end()}); }

static std::map<std::string, SavedValueList> Lists() {
  return {{kHearts, ReadList("*Key = 1\n*Value = \"First (save)\"\n*Key = 2\n*Value = \"Second (SAVE)\"\n*Key = 82\n*Value = \"Other (save)\"\n")},
          {kGame, ReadList("; a comment\n*Key = 1\n*Value = \"World (save) <4>\"\n*Key = 2\n*Value = \"Not kept <7>\"\n*Key = 3\n*Value = \"Lasts <1> (Persistent)\"\n")},
          {kOptions, ReadList("*Key=6\n*Value=\"Language\"\n*Key=7\n*Value=\"Volume <2600>\"\n")}};
}

static std::optional<SavedGames::Answer> Ask(SavedGames& games, int action, const std::string& file, SavedGames::Values& values) {
  const auto links = ReadLinks(Group("actor", {LinkOf(Cause("Setup"), {Event("MemU.", {Value("a", action), Words("fnam", file)})})}));
  return games.Handle(links.All().at(0).events.at(0).parameters, values);
}

static void TestLists() {
  const auto lists = Lists();
  CHECK(lists.at(kGame).at(1).first == 4 && lists.at(kGame).at(1).isSaved && !lists.at(kGame).at(2).isSaved);
  CHECK(lists.at(kHearts).at(2).isSaved && lists.at(kHearts).at(2).first == 0);
}

static void TestGames(const std::filesystem::path& folder) {
  SavedGames games(Lists(), folder);
  const auto first = games.FirstValues();
  CHECK(first.at({kGame, 1}) == 4 && first.at({kGame, 2}) == 7);
  CHECK((games.PassingValues() == SavedGames::Values{{{kGame, 2}, 7}, {{kOptions, 6}, 0}, {{kOptions, 7}, 2600}}));

  auto values = first;
  auto answer = Ask(games, 3, "game", values); // is there room?
  CHECK(answer && answer->action == 8 && answer->result == SavedGames::kWorked);
  CHECK((values.at({kCard, 11}) == 0 && values.at({kCard, 2}) == 0 && values.at({kCard, 20}) == -1));
  answer = Ask(games, 1, "game2", values);
  CHECK(answer && answer->action == 2 && answer->result == SavedGames::kNoFile);

  values[{kHearts, 1}] = values[{kHearts, 2}] = values[{kHearts, 82}] = 1;
  values[{kGame, 1}] = 0; // not what it is at first: must be kept as well
  values[{kGame, 2}] = 9;
  answer = Ask(games, 0, "game2new", values);
  CHECK(answer && answer->action == 1 && answer->result == SavedGames::kWorked);
  CHECK((values.at({kCard, 11}) == 1 && values.at({kCard, 4}) == 1 && values.at({kCard, 10}) == 2 && values.at({kCard, 22}) == 2));

  auto other = first;
  other[{kGame, 2}] = 5;
  other[{kHearts, 3}] = 0;
  answer = Ask(games, 1, "game2", other);
  CHECK(answer && answer->result == SavedGames::kWorked);
  CHECK((other.at({kHearts, 1}) == 1 && other.at({kHearts, 82}) == 1 && other.at({kGame, 1}) == 0));
  CHECK((other.at({kGame, 2}) == 5)); // not one of the saved ones

  // The options are apart from the games, and the language stays
  values[{kOptions, 7}] = 100;
  values[{kOptions, 6}] = 3;
  CHECK(Ask(games, 5, "options", values)->result == SavedGames::kNoFile);
  CHECK(Ask(games, 0, "options", values)->result == SavedGames::kWorked);
  CHECK(Ask(games, 5, "options", values)->result == SavedGames::kWorked);
  other[{kOptions, 6}] = 1;
  CHECK(Ask(games, 1, "options", other)->result == SavedGames::kWorked);
  CHECK((other.at({kOptions, 7}) == 100 && other.at({kOptions, 6}) == 1 && other.at({kHearts, 1}) == 1));

  CHECK(Ask(games, 2, "game2", values)->action == 4);
  CHECK((values.at({kCard, 4}) == 0 && values.at({kCard, 22}) == -1));
  CHECK(Ask(games, 0, "../elsewhere", values)->result == SavedGames::kFailed);
  CHECK(Ask(games, 0, "game7", values)->result == SavedGames::kFailed);
  CHECK(!Ask(games, 6, "", values));
}

static void TestDamagedFiles(const std::filesystem::path& folder) {
  SavedGames games(Lists(), folder);
  auto values = games.FirstValues();
  values[{kHearts, 1}] = 1;
  CHECK(Ask(games, 0, "game0", values)->result == SavedGames::kWorked);
  std::ifstream in(folder / "game0.txt", std::ios::binary);
  const std::string whole{std::istreambuf_iterator<char>(in), {}};
  in.close();
  const auto before = values;
  for (std::size_t length = 0; length + 2 < whole.size(); ++length) {
    std::ofstream(folder / "game0.txt", std::ios::binary) << whole.substr(0, length);
    auto now = before;
    CHECK(Ask(games, 1, "game0", now)->result == SavedGames::kDamaged);
    CHECK((now.at({kHearts, 1}) == 1 && now.at({kGame, 1}) == 4)); // nothing was changed
  }
  // A folder that cannot be made: there is a file with its name
  SavedGames nowhere(Lists(), folder / "game0.txt" / "below");
  CHECK(Ask(nowhere, 0, "game1", values)->result == SavedGames::kFailed);
  // The Xbox has one number for all errors.
  SavedGames xbox(Lists(), {}, vexxed::Console::Xbox);
  CHECK(Ask(xbox, 5, "options", values)->result == SavedGames::kXboxError);
  CHECK(Ask(xbox, 0, "options", values)->result == SavedGames::kWorked);
}

int main() {
  TestLists();
  TestGames({});
  const auto folder = std::filesystem::temp_directory_path() / ("vexxed-saved-games-test-" + std::to_string(std::random_device{}()));
  std::filesystem::remove_all(folder);
  TestGames(folder);
  TestDamagedFiles(folder);
  std::filesystem::remove_all(folder);
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}

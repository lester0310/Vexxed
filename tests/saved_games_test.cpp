// Tests of the saved games: what the menus ask for, and files that are damaged.
#include "menu/saved_games.hpp"
#include "link_builder.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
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
  SavedGames retail(Lists(), {}, vexxed::Console::PlayStation2);
  SavedGames preview(Lists(), {}, vexxed::Console::PlayStation2, true);
  CHECK(Ask(retail, 5, "options", values)->result == SavedGames::kNoFile);
  CHECK(Ask(preview, 5, "options", values)->result == 1);
  CHECK(Ask(preview, 5, "game0", values)->result == SavedGames::kNoFile);
  CHECK(Ask(preview, 0, "options", values)->result == SavedGames::kWorked);
  CHECK(Ask(preview, 5, "options", values)->result == SavedGames::kWorked);

  // The Xbox has one number for all errors.
  SavedGames xbox(Lists(), {}, vexxed::Console::Xbox);
  CHECK(Ask(xbox, 5, "options", values)->result == SavedGames::kXboxError);
  CHECK(Ask(xbox, 0, "options", values)->result == (SavedGames::kWorked | SavedGames::kXboxWorked));
}

static void TestPlayedTime(const std::filesystem::path& folder) {
  SavedGames games(Lists(), folder);
  auto values = games.FirstValues();
  games.AddPlayedTime(123.5);
  CHECK(std::fabs(games.PlayedTime() - 123.5) < 0.01);
  CHECK(Ask(games, 0, "game0", values)->result == SavedGames::kWorked);

  SavedGames reloaded(Lists(), folder);
  CHECK(reloaded.PlayedTime() == 0);
  auto loadedValues = reloaded.FirstValues();
  CHECK(Ask(reloaded, 1, "game0", loadedValues)->result == SavedGames::kWorked);
  CHECK(std::fabs(reloaded.PlayedTime() - 123.5) < 0.01);
}

static void TestImportOriginalSave() {
  SavedGames games(Lists(), {});
  auto values = games.FirstValues();
  const auto push32 = [](std::vector<std::uint8_t>& buf, std::uint32_t v) {
    buf.push_back(static_cast<std::uint8_t>((v >> 24) & 0xff));
    buf.push_back(static_cast<std::uint8_t>((v >> 16) & 0xff));
    buf.push_back(static_cast<std::uint8_t>((v >> 8) & 0xff));
    buf.push_back(static_cast<std::uint8_t>(v & 0xff));
  };
  // Build a .gci-prefixed binary CMascotSavedGame payload
  std::vector<std::uint8_t> gci(64, 0);
  gci[0] = 'G'; gci[1] = 'J'; gci[2] = 'X'; gci[3] = 'E';
  push32(gci, 1); // version
  push32(gci, 0); // checksum
  const float played = 456.25f;
  std::uint32_t playedBits = 0;
  std::memcpy(&playedBits, &played, 4);
  push32(gci, playedBits);
  push32(gci, 2); // 2 saved values
  push32(gci, 9);
  push32(gci, 1);
  CHECK(games.ImportOriginalSave(gci, values));
  CHECK(std::fabs(games.PlayedTime() - 456.25) < 0.01);
  CHECK((values.at({kGame, 1}) == 9 && values.at({kHearts, 1}) == 1));
  CHECK(!games.ImportOriginalSave({1, 2, 3}, values));
}

int main() {
  TestLists();
  TestGames({});
  const auto folder = std::filesystem::temp_directory_path() / ("vexxed-saved-games-test-" + std::to_string(std::random_device{}()));
  std::filesystem::remove_all(folder);
  TestGames(folder);
  TestPlayedTime(folder);
  TestImportOriginalSave();
  TestDamagedFiles(folder);
  std::filesystem::remove_all(folder);
  if (failures == 0)
    std::printf("All tests passed\n");
  return failures == 0 ? 0 : 1;
}

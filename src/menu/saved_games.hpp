// The port's saved games: what the menus ask of the memory card with the event "MemU.", done with files in a folder.
//
// The original stores the values with the mark "(save)" in the lists data\history\*.hst (see docs/notes/menus.md). The port stores the same
// ones, but as text: each line is a file, the number of the value in it, and the value. There are four games and the options.
// The rules follow CJinxedGame (AssignMemoryUnitData, HandleCheckAvailableSpaceComplete), CMascotSavedGame and
// CMemoryUnitLinkEvent of Vexx Decompiled.
//
// Only in the port: each world that a player has made (files/custom_worlds.hpp) has a saved game of its own, worlds/NAME.txt, in the same
// form. While Vexx is in one, the values of the campaign are kept aside, and nothing can reach the four games.
#pragma once

#include "files/saved_values.hpp"
#include "files/console.hpp"
#include "game/level_links.hpp"

#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>

namespace vexxed {

class SavedGames {
public:
  using Values = LevelLinks::SavedValues;
  // What the original answers with the cause "MemU": bits for what was asked, and for how it ended
  struct Answer {
    std::uint32_t action, result;
  };
  // Bit 2 + the number of the error in GC_MemoryCard.cpp: 0 none, 16 no file, 23 bad data, 12 it cannot be written
  static constexpr std::uint32_t kWorked = 1u << 2, kNoFile = 1u << 18, kDamaged = 1u << 25, kFailed = 1u << 14;
  static constexpr std::uint32_t kXboxError = 1; // the menus of the Xbox know only this one
  // Some of them wait for this instead of kWorked: after saving the options, and in the check before a game is loaded. No menu
  // of the disc waits for both after the same question, so the answer has both.
  static constexpr std::uint32_t kXboxWorked = 1u << 1;

  // `lists`: the lists of values by the name of their file, such as "data\history\game.hst". `folder`: empty: saves live only as long
  // as this object. `console`: whose menus ask
  SavedGames(std::map<std::string, SavedValueList> lists, std::filesystem::path folder, Console console = Console::GameCube, bool ps2Prototype = false);

  Values FirstValues() const; // of a new game
  Values PassingValues() const; // the first values of all that are neither saved nor lasting: what the death of Vexx sets back
  // Does what the event asks, with the values of the running game. Returns nothing if the original does not answer.
  std::optional<Answer> Handle(const LinkParameters& event, Values& values);
  // CMascotSavedGame::FillSavedGameBuffer / ProcessSavedGameBuffer: total played seconds stored in game saves.
  void AddPlayedTime(double seconds) { if (seconds > 0) m_playedTime += seconds; }
  void ResetPlayedTime() { m_playedTime = 0; }
  double PlayedTime() const { return m_playedTime; }

  // Vexx goes into the world with this name. `now`: the values of the running game. Returns those of the world: as in a new game, or as
  // they were saved there. The options stay.
  Values EnterWorld(const std::string& name, const Values& now);
  // Returns the values of the campaign, as they were before. The options stay.
  Values LeaveWorld(const Values& now);
  const std::string& World() const { return m_world; } // its name; empty: he is in the campaign
  bool SaveWorld(const Values& values);
  int CountWorldHearts(const std::string& name, const std::set<int>& hearts) const; // how many of these he has there
  void EraseWorld(const std::string& name);

  // Imports a binary GameCube memory-card save buffer (CMascotSavedGame) into `values` and `playedTime`.
  bool ImportOriginalSave(const std::vector<std::uint8_t>& data, Values& values) const;

private:
  bool IsSaved(const std::string& name) const;
  std::optional<std::string> ReadFile(const std::string& name) const;
  bool WriteFile(const std::string& name, const std::string& text);
  std::uint32_t Save(const std::string& name, const Values& values);
  std::uint32_t Load(const std::string& name, Values& values) const;
  int CountHearts(int game) const; // that Vexx has in it; -1 if there is no such game

  std::map<std::string, SavedValueList> m_lists;
  std::filesystem::path m_folder;
  Console m_console;
  bool m_ps2Prototype;
  std::map<std::string, std::string> m_memory; // the files, without a folder
  mutable double m_playedTime = 0;
  std::string m_world;
  std::pair<Values, double> m_campaign; // and its played time, while he is in a world
};

} // namespace vexxed

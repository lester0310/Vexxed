// The window of the editor: the bar at the top, the lists at the left, the picture in the middle and the settings at the right.
#pragma once

#include "arenas.hpp"
#include "challenges.hpp"
#include "puzzles.hpp"
#include "session.hpp"
#include "setting_info.hpp"
#include "view.hpp"
#include "world_objects.hpp"

#include "explorer/settings.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>

#include <filesystem>
#include <functional>
#include <future>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace vexxed::editor {

class Window {
public:
  // `folder`: for the settings, the automatic copy and playing
  Window(SDL_Window* window, std::filesystem::path folder);
  void Open(const std::string& path); // a disc, a folder with the game, or a project
  void Draw(float width, float height); // once a frame: the level, then everything else
  void TakeFingers(const SDL_Event& event); // what ImGui does not know: two fingers on a touchpad
  // The player wants to close the program. It asks first if something would be lost.
  void AskToClose() { m_wantsToClose = true; }
  bool IsDone() const { return m_isDone; }
  void SaveSettings(int width, int height);

private:
  enum class Job { None, OpenDisc, OpenFolder, OpenProject, SaveProject, Export, NewWorld, OtherMap, SolidMap, LostMap, OwnModel, OtherOwnModel, Music, Picture };

  void Pick(Job job);
  void TakePick();
  void Do(const std::function<void()>& next); // now, or after a question if there are changes that are not saved
  void Save(bool asks);
  void Play(bool fromStart = false);
  void Shortcuts();
  void Welcome();
  void Bar();
  void LevelList();
  void Tools();
  void Footer();
  void Questions();
  void Delete();
  void Duplicate();
  // panels.cpp
  struct Row {
    std::string type; // for its picture; empty: none
    std::string title, line;
    Kind kind;
    bool isSelected;
  };
  bool ListRow(const Row& row); // of the lists. Returns whether it has been clicked
  void ObjectList();
  std::string TitleOf(Key key);
  void Catalog();
  void Inspector();
  void PlaceFields(const Entry& entry);
  void AddSetting(const Entry& entry);
  // For all parts of a node. Returns whether something has changed. `link`: the kind of the cause or event that it is, see FindSetting
  bool Fields(TextNode& node, int level, const std::string& link = {});
  bool Field(TextNode& part, const std::string& link);
  bool KnownField(const SettingInfo& info, TextNode& part); // with checkboxes, choices or a color
  void LinkedObjects(const Entry& entry);
  // build_panel.cpp
  void BuildButtons();
  void SpreadFields();
  std::vector<TypeEntry> OwnRows(); // for the catalog: groups and models of the player's own
  void RemoveOwn();                 // for the chosen one of these
  void OwnFields(const std::string& type);
  void TogetherFields(); // for all that is selected
  // `file`: for remembering which materials have white. `now`: those that are see-through already
  void ClearFields(const std::string& file, const MapFile& map, const std::set<std::string>& now, const std::function<void(std::set<std::string>)>& change);
  // world_panel.cpp
  void WorldPanel(); // of a world of the player's own
  void MapFields(const World& world);
  void GoalFields();
  void SkyFields(const World& world);
  bool TimeFields(const World& world); // whether something has changed
  void PaintFields(const World& world);
  std::optional<LevelDocument> ChooseLevel(const char* label, const char* help); // one of the game, when it has just been chosen
  void CheckPanel();
  // mechanics_panel.cpp
  void MechanicsPanel(); // zones, puzzles, ways to other levels and bosses
  void ZoneButtons();
  void PuzzleFields();
  void PortalFields();
  void ArenaButtons();
  float HeightOf(const std::string& type); // see zones.hpp
  // challenge_panel.cpp
  bool ChosenObjects(const char* label, std::vector<Key>& keys, const char* none); // a list that is filled from the selection. Whether it has changed
  bool ThenFields(Then& then, std::vector<Key>& results);
  void WayButtons();
  void MessageFields(const Entry& entry); // of a zone that shows one
  void WavesFields();
  void RaceFields();
  void StandOnGround(const std::vector<Key>& rings);
  void TestChoices();
  void WaysCheck(); // traps, and what is out of reach
  // links_panel.cpp
  void PathFields(const Entry& entry); // of an object that follows one, or of the path itself
  void PointFields(Key path);
  void LinkFields(const Entry& entry); // what happens when, as a list
  std::string DescribeTarget(const TextNode& event, long long self);
  std::optional<long long> ChooseObject(const char* label); // from a list. The ID, when one has just been chosen

  SDL_Window* m_window;
  std::filesystem::path m_folder;
  explorer::ExplorerSettings m_settings;
  Session m_session;
  View m_view;
  Job m_job = Job::None;
  std::future<std::pair<std::string, std::string>> m_pick; // the path and an error
  std::function<void()> m_next; // what waits for the answer to the question about changes
  bool m_asks = false, m_asksToDelete = false, m_wantsToClose = false, m_isDone = false, m_offersCopy = false;
  std::string m_title;
  std::string m_installed; // the folder of the installed game, or empty
  bool m_hasLists = true; // the panel at the left
  char m_objectFilter[128]{}, m_typeFilter[128]{}, m_levelFilter[64]{}, m_settingFilter[64]{}, m_targetFilter[64]{}, m_startName[64] = "entrance";
  int m_objectKind = -1, m_typeKind = -1;
  std::string m_type; // chosen in the catalog
  std::string m_pickFor; // the own model that gets another file
  int m_spreadCount = 5;
  char m_groupName[64]{};
  std::optional<std::vector<std::string>> m_groups; // nothing: they must be read again
  std::map<std::string, std::vector<std::string>> m_white; // by file: materials with white, see MapFile::FindWhite
  bool m_hadPopup = false; // in the frame before
  unsigned m_edit = 1u << 30; // the number of the change in the panel that goes on, see LevelDocument::Change
  double m_copyAt = 0;
  Puzzle m_puzzle;
  Waves m_waves;
  Race m_race;
  bool m_racesForPickups = false;
  Session::Test m_test;
  std::optional<Reach> m_ways;
  std::pair<std::string, unsigned> m_waysOf; // the level and its revision
  bool m_hasArenaPlatform = true;
  std::string m_portalLevel;
  std::vector<std::string> m_entrances; // the start points of that level
  int m_entrance = 0;                   // 0: the usual start, 1: the first of those
  bool m_movesObjects = true, m_removesWorld = false;
  View::Brush m_brush; // the last one, for the next time
  std::vector<Problem> m_problems;
  std::optional<std::pair<std::string, unsigned>> m_checked; // the level and its revision that m_problems belongs to
};

} // namespace vexxed::editor

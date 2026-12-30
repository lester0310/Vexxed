// What is open in the editor: the disc, the project with its levels, and what is selected. The window shows it and tells it what to do.
//
// The disc and the levels are read on another thread. As long as that runs (IsBusy), nothing else may use the files.
#pragma once

#include "own_models.hpp"
#include "project.hpp"
#include "reach.hpp"
#include "stage.hpp"
#include "walked.hpp"
#include "world.hpp"

#include "files/game_disc.hpp"
#include "files/game_files.hpp"

#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct SDL_Process;

namespace vexxed::editor {

struct LevelEntry {
  std::string file, label;
  int world = 0; // 0: not known
};
struct TypeEntry {
  std::string file, label;
  Kind kind = Kind::Other;
  std::size_t used = 0; // so often in all levels together
};

constexpr char kModelFolder[] = "worlds"; // in the folder of the editor: the maps of worlds, as it shows them
constexpr char kGroupFolder[] = "groups";

class Session {
public:
  // `folder`: for the automatic copy of the project, and for playing
  explicit Session(std::filesystem::path folder) : m_folder(std::move(folder)) {}
  ~Session();

  void OpenDisc(const std::string& path);
  void OpenLevel(const std::string& level);
  void Update(); // once a frame: takes what the other thread has read
  bool IsBusy() const { return m_opening.valid() || m_loading.valid(); }
  const std::string& BusyWith() const { return m_busyWith; }

  bool HasDisc() const { return m_disc != nullptr; }
  const std::string& DiscPath() const { return m_path; }
  const std::string& DiscName() const { return m_description; }
  const std::vector<LevelEntry>& Levels() const { return m_levels; }
  const std::vector<TypeEntry>& Types() const { return m_types; }

  // Worlds of the player's own. What they are made of is in their document, see world.hpp.
  struct Ground {
    std::shared_ptr<const MapFile> map, solid; // `solid`: null if the map itself is solid
    std::vector<FaceMark> marks;               // of the solid one
    std::vector<Surface> surfaces;             // the same, as they are painted now
    std::shared_ptr<const Neighbors> neighbors;
    const MapFile& Solid() const { return solid ? *solid : *map; }
  };
  void NewWorld(const std::filesystem::path& map);
  bool IsWorld() const { return IsWorldName(m_project.openLevel); }
  const World* OpenWorld() { return Scene() && IsWorld() ? &m_world : nullptr; } // null: a level of the game, or none
  const Ground& OpenGround() const { return m_ground; }
  void ChangeWorld(const World& world, const std::string& label, unsigned gesture);
  // Also turns and moves the objects, so that they stay at their places in the map
  void MoveWorld(const World& world, bool withObjects, const std::string& label, unsigned gesture);
  // The world whose map is not where it was, or empty. Then the window asks for it, and calls the next one.
  const std::string& LostMap() const { return m_lostMap; }
  void FindMap(const std::filesystem::path& map);
  void ForgetLostMap() { m_lostMap.clear(); }
  void RemoveWorld();
  // Models of the player's own in the open level, see own_models.hpp
  std::string AddOwn(OwnModel model); // from a file or a block. Its type, or empty after a message
  void ReadOwnAgain(const std::string& type); // its file has changed
  std::shared_ptr<const MapFile> MapOfOwn(const OwnModel& model, std::string& error) const;
  // Groups of objects, see placing.hpp. They are files in the folder of the editor, so that all projects have them.
  std::vector<std::string> Groups() const;
  bool SaveGroup(const std::string& name); // of what is selected
  void RemoveGroup(const std::string& name);
  std::vector<Key> PutGroup(const std::string& name, const Vector& place); // the keys of its objects; empty after a message
  std::optional<LevelDocument> ReadOther(const std::string& level); // a level of the game, to take something from it

  Project& GetProject() { return m_project; }
  const std::filesystem::path& ProjectFile() const { return m_projectFile; }
  const std::string& Level() const { return m_project.openLevel; }
  LevelDocument* Document(); // null without an open level
  Stage* Scene() { return m_loading.valid() ? nullptr : m_stage.get(); }
  bool JustOpened() { return std::exchange(m_justOpened, false); } // a level

  bool HasUnsaved() const { return m_savedText != TextNow(); }
  bool Save(const std::filesystem::path& file);
  bool OpenProject(const std::filesystem::path& file);
  void NewProject();
  bool Export(const std::filesystem::path& folder);
  // Starts the game with this level as it is now. `from`: his feet, and where he looks, as in Level::Start
  struct Test { // what Vexx has at the start
    int jars = 0, shards = 0, hearts = 0;
    bool isSafe = false, canFly = false; // nothing hurts him; the cheat of the game for flying
  };
  bool Play(const vexxed::Level::Start& from, const Test& test);
  const std::vector<WalkedStep>& Walked() const { return m_walked; } // in the last test, if it was in this level
  void ForgetWalked() { m_walked.clear(); }
  // Where Vexx can go in the open world, see reach.hpp. It takes a moment.
  Reach FindWays() const;
  // The copy that is written on its own while there are changes that are not saved. It stays when the program ends without a goodbye.
  std::filesystem::path CopyFile() const { return m_folder / "autosave.vexxedit"; }
  void SaveCopy();
  void ForgetCopy();
  void PutCopyAside(); // keeps it under another name, so that the next one does not take its place

  // Selected objects and paths, the last one is the one that counts for the handles. Those that are gone are taken out.
  const std::vector<Key>& Selected() const { return m_selected; }
  bool IsSelected(Key key) const;
  void Select(std::vector<Key> keys);
  void Toggle(Key key);
  std::optional<std::size_t> point; // of the selected path, if only one of its points is meant

  void Say(std::string message, bool isProblem = false);
  const std::string& Message() const { return m_message; }
  bool IsProblem() const { return m_isProblem; }

private:
  struct Opened {
    std::string path, error;
    std::unique_ptr<GameDisc> disc;
    std::unique_ptr<GameFiles> files;
    std::vector<LevelEntry> levels;
    std::vector<TypeEntry> types;
  };
  struct Loaded {
    std::string level, error;
    std::optional<EditedLevel> edited; // nothing: the project has it already
    std::unique_ptr<Stage> stage;
    Ground ground;
    std::string lostMap;
  };
  static std::shared_ptr<const MapFile> OpenOwnModel(const OwnModel& model, const std::filesystem::path& beside, std::string& error);
  // Writes the files that show it here. Returns false, and a message in `error`, if that is not possible.
  static bool ShowOwn(const OwnModel& model, const std::filesystem::path& folder, const std::filesystem::path& beside, std::string& error);
  void FollowOwn(); // after a change of the document
  static void LoadWorld(GameFiles& files, const std::filesystem::path& folder, const std::filesystem::path& beside, const LevelDocument& document, Loaded& out);
  static LevelDocument MakeWorld(GameFiles& files, const std::string& path, const MapFile& map, const std::string& sky);
  std::optional<GameFilesOut> Build(const std::string& level, LevelDocument& document, std::string& error) const;
  void FollowWorld(); // after a change of the document
  static Opened ReadDisc(std::string path);
  static std::optional<EditedLevel> ReadLevel(GameFiles& files, const std::string& level, std::string& error);
  const std::string& TextNow() const; // of all changes; empty: none
  void WatchGame(); // says why, if the game that Play has started ends with an error
  void ReadWay();   // that Vexx has walked

  std::filesystem::path m_folder;
  std::string m_path, m_description, m_busyWith;
  std::unique_ptr<GameDisc> m_disc;
  std::unique_ptr<GameFiles> m_files; // goes before the disc
  std::vector<LevelEntry> m_levels;
  std::vector<TypeEntry> m_types;
  Project m_project;
  std::filesystem::path m_projectFile;
  std::string m_savedText, m_copiedText;
  mutable std::string m_textNow, m_textFor; // the last result of TextNow, and what it belongs to
  std::unique_ptr<Stage> m_stage;
  World m_world; // of the open level, if it is one
  Ground m_ground;
  NodePtr m_worldNode;
  std::map<std::string, OwnModel> m_shownOwn; // as the files are that the stage has
  std::string m_lostMap, m_lostLevel;
  unsigned m_shown = 0; // the revision of the document that the stage shows
  bool m_justOpened = false;
  std::vector<Key> m_selected;
  std::string m_message;
  bool m_isProblem = false;
  SDL_Process* m_game = nullptr; // the last one that Play has started, as long as it runs
  std::vector<WalkedStep> m_walked;
  std::string m_walkedLevel;
  std::uint64_t m_walkedRead = 0; // when, in milliseconds
  std::future<Opened> m_opening;
  std::future<Loaded> m_loading;
};

} // namespace vexxed::editor

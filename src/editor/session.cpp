#include "session.hpp"

#include "files/game_text.hpp"
#include "files/mods.hpp"
#include "files/tree_archive.hpp"
#include "menu/level_name.hpp"
#include "menu/port_pages.hpp"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_process.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>
#include <system_error>
#include <utility>

namespace vexxed::editor {
namespace {

namespace fs = std::filesystem;

// The name of a file as this program writes it: from data\ on
std::string GameName(const std::string& name) {
  const std::string clean = CleanFileName(name);
  const std::size_t root = clean.find("data\\");
  return root == std::string::npos ? clean : clean.substr(root);
}

// The list of objects that a level names
std::string FindList(GameFiles& files, const std::string& level, std::string& error) {
  const auto data = files.Read(level, error);
  const auto file = data ? TextDocument::Read(*data, error) : std::nullopt;
  if (!file)
    return {};
  for (const TextNode& part : file->parts) {
    if (const TextNode* const list = part.Find("actorinstances"); list && !list->Text().empty())
      return GameName(list->Text());
  }
  error = "it has no list of objects";
  return {};
}

constexpr char kLog[] = "game.txt"; // what the game writes while it is played from here
constexpr char kWay[] = "trail.txt"; // where Vexx has been
constexpr int kShardsItem = 7, kJarsItem = 8, kHeartsItem = 9; // of game.hst
constexpr int kLastWorld = 12; // the last one with a name

// The links of a level say in which world it is: they write its number in the saved game, where the name that the game shows comes from.
void CountWorlds(const TextNode& node, int wanted, std::map<int, int>& found) {
  const TextNode *const file = node.Find("hstf"), *const item = node.Find("itm"), *const value = node.Find("val");
  if (file && item && value && GameName(file->Text()) == "data\\history\\game.hst" && static_cast<int>(item->Number()) == wanted &&
      value->Number() >= 1 && value->Number() <= kLastWorld)
    ++found[static_cast<int>(value->Number())];
  for (const TextNode& part : node.parts)
    CountWorlds(part, wanted, found);
}

int WorldOf(const TextDocument& list) {
  // Of game.hst: the world, see game/hub.cpp, and the music of the big levels outside, which only have this one. It has the same numbers.
  std::map<int, int> found;
  for (const int item : {52, 109}) {
    for (std::size_t i = 0; i < list.parts.size() && (item == 52 || found.empty()); ++i)
      CountWorlds(list.parts[i], item, found);
  }
  const auto most = std::max_element(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
  return most == found.end() ? 0 : most->first;
}

GameTexts ReadWorldNames(GameFiles& files) {
  std::string ignored;
  const auto data = files.Read(LevelName::kTexts, ignored);
  return data ? ParseTexts(*data, ignored).value_or(GameTexts{}) : GameTexts{};
}

template <class T> bool IsReady(const std::future<T>& future) {
  return future.valid() && future.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

} // namespace

Session::~Session() {
  // The other thread uses the files.
  if (m_opening.valid())
    m_opening.wait();
  if (m_loading.valid())
    m_loading.wait();
  SDL_DestroyProcess(m_game); // the game goes on
}

std::optional<EditedLevel> Session::ReadLevel(GameFiles& files, const std::string& level, std::string& error) {
  if (IsWorldName(level)) // its project has everything
    return EditedLevel{level.substr(0, level.size() - 4) + ".ati", EmptyLevel()};
  std::string list = FindList(files, level, error);
  const auto data = list.empty() ? std::nullopt : files.Read(list, error);
  auto document = data ? LevelDocument::Read(*data, error) : std::nullopt;
  if (!document) {
    if (error.empty())
      error = "there is no such level on this disc";
    return std::nullopt;
  }
  return EditedLevel{std::move(list), std::move(*document)};
}

Session::Opened Session::ReadDisc(std::string path) {
  Opened out;
  out.path = std::move(path);
  out.disc = GameDisc::Open(out.path, out.error);
  auto archive = out.disc ? out.disc->OpenArchive(out.error) : std::nullopt;
  if (!archive)
    return out;
  out.files = std::make_unique<GameFiles>(std::move(*archive));
  std::vector<std::string> names;
  for (const auto& [name, entry] : out.files->Names()) {
    if (name.starts_with("data\\levels\\") && name.ends_with(".atr"))
      names.push_back(name);
  }
  std::vector<LevelEntry> found;
  std::set<std::string> known;
  for (const auto& choice : FindPlayableLevels(names)) {
    found.push_back({choice.file, choice.label});
    known.insert(choice.file);
  }
  for (const std::string& name : names) {
    if (!known.contains(name))
      found.push_back({name, name.substr(12, name.size() - 16)}); // without data\levels\ and .atr
  }
  // Which types there are is only certain from what the levels use: most have no name in the list of the disc.
  std::map<std::string, std::size_t> used;
  const GameTexts worlds = ReadWorldNames(*out.files);
  for (const LevelEntry& level : found) {
    std::string ignored;
    const std::string list = FindList(*out.files, level.file, ignored);
    const auto data = list.empty() ? std::nullopt : out.files->Read(list, ignored);
    const auto file = data ? TextDocument::Read(*data, ignored) : std::nullopt;
    if (!file)
      continue;
    out.levels.push_back(level);
    out.levels.back().world = known.contains(level.file) ? WorldOf(*file) : 0; // menus write numbers of worlds too
    if (const auto name = worlds.find(LevelName::TextNumber(out.levels.back().world)); name != worlds.end())
      out.levels.back().label = name->second + "  (" + level.label + ")";
    for (const TextNode& part : file->parts) {
      if (IsObject(part))
        ++used[TypeOf(part)];
    }
  }
  std::stable_sort(out.levels.begin(), out.levels.end(), [](const LevelEntry& a, const LevelEntry& b) {
    return (a.world ? a.world : kLastWorld + 1) < (b.world ? b.world : kLastWorld + 1);
  });
  for (const auto& [name, entry] : out.files->Names()) {
    if (name.starts_with("data\\actors\\") && name.ends_with(".atr"))
      used.try_emplace(name);
  }
  for (const auto& [name, count] : used) {
    if (out.files->Has(name))
      out.types.push_back({name, LabelOf(name), KindOf(name), count});
  }
  std::stable_sort(out.types.begin(), out.types.end(), [](const TypeEntry& a, const TypeEntry& b) {
    return a.kind != b.kind ? a.kind < b.kind : a.label < b.label;
  });
  if (out.levels.empty())
    out.error = "This disc has no levels that can be read.";
  return out;
}

void Session::OpenDisc(const std::string& path) {
  if (IsBusy())
    return;
  std::error_code problem;
  const fs::path whole = fs::absolute(TextToPath(path), problem);
  NewProject();
  m_files.reset(); // only one disc can be open
  m_disc.reset();
  m_busyWith = "Reading the game";
  m_opening = std::async(std::launch::async, ReadDisc, problem ? path : PathToText(whole));
}

void Session::OpenLevel(const std::string& level) {
  if (IsBusy() || !m_files)
    return;
  m_selected.clear();
  point.reset();
  m_lostMap.clear();
  m_busyWith = "Loading the level";
  const auto known = m_project.levels.find(level);
  const std::optional<LevelDocument> document = known == m_project.levels.end() ? std::nullopt : std::optional(known->second.document);
  m_files->SetModFolders({m_folder / kModelFolder});
  if (IsWorldName(level)) {
    if (!document)
      return Say("This world is not in the project.", true);
    m_loading = std::async(std::launch::async, [files = m_files.get(), level, document, folder = m_folder / kModelFolder, beside = m_projectFile.parent_path()] {
      Loaded out;
      out.level = level;
      LoadWorld(*files, folder, beside, *document, out);
      return out;
    });
    return;
  }
  m_loading = std::async(std::launch::async, [files = m_files.get(), level, document, folder = m_folder / kModelFolder, beside = m_projectFile.parent_path()] {
    Loaded out;
    out.level = level;
    if (!document)
      out.edited = ReadLevel(*files, level, out.error);
    if (!document && !out.edited)
      return out;
    for (const auto& [key, model] : OwnModelsOf(document ? *document : out.edited->document))
      if (std::string problem; !ShowOwn(model, folder, beside, problem))
        std::fprintf(stderr, "WARNING: The model %s cannot be shown: %s\n", model.name.c_str(), problem.c_str());
    out.stage = std::make_unique<Stage>(*files);
    if (!out.stage->Load(level, document ? *document : out.edited->document, out.error))
      out.stage.reset();
    return out;
  });
}

void Session::Update() {
  WatchGame();
  if (IsReady(m_opening)) {
    Opened opened = m_opening.get();
    if (!opened.error.empty() || !opened.files) {
      Say(opened.error.empty() ? "The game cannot be read." : opened.error, true);
    } else {
      m_path = std::move(opened.path);
      m_disc = std::move(opened.disc);
      m_files = std::move(opened.files);
      m_levels = std::move(opened.levels);
      m_types = std::move(opened.types);
      m_description = m_disc->Description();
      Say("Choose a level to begin.");
    }
  }
  if (IsReady(m_loading)) {
    Loaded loaded = m_loading.get();
    if (!loaded.lostMap.empty()) {
      m_lostMap = loaded.lostMap;
      m_lostLevel = loaded.level;
      Say(loaded.error, true);
    } else if (!loaded.stage) {
      Say("This level cannot be opened: " + loaded.error, true);
    } else {
      if (loaded.edited)
        m_project.levels.insert_or_assign(loaded.level, std::move(*loaded.edited));
      m_project.openLevel = loaded.level;
      m_walked.clear();
      ReadWay(); // back in the level of the last test
      m_stage = std::move(loaded.stage);
      m_ground = std::move(loaded.ground);
      m_worldNode.reset();
      m_shownOwn.clear();
      for (const auto& [key, model] : OwnModelsOf(*Document()))
        m_shownOwn.emplace(model.type, model);
      if (IsWorld())
        FollowWorld();
      m_shown = Document()->Revision();
      m_justOpened = true;
      const std::size_t missing = m_stage->Warnings().size();
      for (const std::string& warning : m_stage->Warnings())
        std::fprintf(stderr, "WARNING: %s\n", warning.c_str());
      Say(std::to_string(m_stage->Things().size()) + " objects and paths" + (missing ? ", " + std::to_string(missing) + " models cannot be shown" : ""));
    }
  }
  if (LevelDocument* const document = Document(); document && Scene() && document->Revision() != m_shown) {
    FollowOwn();
    m_stage->Follow(*document);
    m_shown = document->Revision();
    if (IsWorld())
      FollowWorld();
    const auto isGone = [&](Key key) { return !m_stage->Find(key); };
    std::erase_if(m_selected, isGone);
    if (m_selected.empty())
      point.reset();
  }
}

LevelDocument* Session::Document() {
  const auto found = m_project.levels.find(m_project.openLevel);
  return found == m_project.levels.end() || !m_stage ? nullptr : &found->second.document;
}

const std::string& Session::TextNow() const {
  std::string state = m_project.name;
  for (const auto& [level, edited] : m_project.levels)
    state += "|" + level + "|" + std::to_string(edited.document.Revision());
  if (state != m_textFor) { // the window asks in each frame
    Project copy = m_project; // only copies pointers to the parts of the levels
    copy.openLevel.clear();   // looking at another level is no change
    m_textNow = copy.IsChanged() ? copy.Write() : std::string();
    m_textFor = std::move(state);
  }
  return m_textNow;
}

bool Session::Save(const fs::path& file) {
  std::string error;
  const std::string text = m_project.Write();
  if (!WriteWholeFile(file, {text.begin(), text.end()}, error)) {
    Say(error, true);
    return false;
  }
  m_projectFile = file;
  m_savedText = TextNow();
  ForgetCopy();
  Say("Saved " + PathToText(file.filename()));
  return true;
}

bool Session::OpenProject(const fs::path& file) {
  if (IsBusy() || !m_files)
    return false;
  std::string error;
  const auto text = ReadWholeFile(file, error);
  auto project = text ? Project::Read(*text, [&](const std::string& level, std::string& problem) { return ReadLevel(*m_files, level, problem); }, error)
                      : std::nullopt;
  if (!project) {
    Say(error, true);
    return false;
  }
  const std::string level = project->openLevel;
  NewProject();
  m_project = std::move(*project);
  m_textFor.clear();
  m_project.openLevel.clear(); // until it has been loaded
  if (file == CopyFile()) {
    m_copiedText = TextNow();
  } else {
    m_projectFile = file;
    m_savedText = TextNow();
  }
  if (!level.empty())
    OpenLevel(level);
  return true;
}

void Session::NewProject() {
  m_project = {};
  m_textFor.clear();
  m_projectFile.clear();
  m_savedText.clear();
  m_copiedText.clear();
  m_stage.reset();
  m_ground = {};
  m_worldNode.reset();
  m_lostMap.clear();
  m_selected.clear();
  point.reset();
}

bool Session::Export(const fs::path& folder) {
  std::string error;
  if (!ExportMod(m_project, folder, [this](const std::string& level, LevelDocument& document, std::string& problem) { return Build(level, document, problem); }, error)) {
    Say(error, true);
    return false;
  }
  Say("Exported to " + PathToText(folder));
  return true;
}

void Session::ReadWay() {
  m_walkedRead = SDL_GetTicks();
  std::string ignored;
  if (m_walkedLevel == Level())
    if (const auto text = ReadWholeFile(m_folder / "play" / kWay, ignored))
      m_walked = ReadWalked(*text, Level());
}

void Session::WatchGame() {
  int result = 0;
  if (!m_game)
    return;
  constexpr std::uint64_t kEach = 1000;
  const bool isOver = SDL_WaitProcess(m_game, false, &result);
  if (isOver || SDL_GetTicks() - m_walkedRead > kEach)
    ReadWay();
  if (!isOver)
    return;
  SDL_DestroyProcess(std::exchange(m_game, nullptr));
  if (result == 0)
    return;
  // The last error that it has written
  std::string reason, ignored;
  if (const auto log = ReadWholeFile(m_folder / "play" / kLog, ignored)) {
    std::istringstream lines(std::string(log->begin(), log->end()));
    for (std::string line; std::getline(lines, line);)
      if (const auto at = line.find("ERROR: "); at != std::string::npos)
        reason = line.substr(at + 7);
  }
  Say("The game has stopped: " + (reason.empty() ? "it gave the number " + std::to_string(result) : reason), true);
}

bool Session::Play(const vexxed::Level::Start& from, const Test& test) {
  const fs::path folder = m_folder / "play";
  if (Level().empty() || !Export(folder / "level"))
    return false;
#ifdef _WIN32
  constexpr char kProgram[] = "vexxed.exe";
#else
  constexpr char kProgram[] = "vexxed";
#endif
  const char* const base = SDL_GetBasePath();
  fs::path program = TextToPath(base ? base : "") / kProgram;
  std::error_code problem;
  if (!fs::exists(program, problem)) // in an app of macOS, the folder that SDL gives is the one for resources
    program = TextToPath(base ? base : "").parent_path().parent_path() / "MacOS" / kProgram;
  if (!fs::exists(program, problem)) {
    Say("The game is not beside the editor: " + PathToText(program), true);
    return false;
  }
  char place[160];
  std::snprintf(place, sizeof place, "%.3f,%.3f,%.3f,%.1f", from.position[0], from.position[1], from.position[2], from.degrees);
  fs::remove_all(folder / "saves" / "worlds", problem); // each try begins without hearts
  // With a folder for saves of its own, the game leaves the player's saves and other mods alone.
  std::vector<std::string> words = {PathToText(program), m_path, "--mod", PathToText(folder / "level"), "--saves", PathToText(folder / "saves"),
                                          "--level", Level(), "--play", "--from", place, "--trail", PathToText(folder / kWay)};
  for (const auto& [item, value] : {std::pair(kShardsItem, test.shards), std::pair(kJarsItem, test.jars), std::pair(kHeartsItem, test.hearts)})
    if (value > 0)
      words.insert(words.end(), {"--value", "game," + std::to_string(item) + "," + std::to_string(value)});
  if (test.isSafe)
    words.push_back("--god");
  if (test.canFly)
    words.push_back("--fly");
  fs::remove(folder / kWay, problem);
  m_walked.clear();
  m_walkedLevel = Level();
  std::vector<const char*> arguments;
  for (const std::string& word : words)
    arguments.push_back(word.c_str());
  arguments.push_back(nullptr);
  // What it writes goes into a file, so that WatchGame can tell what is wrong, and the game goes on when the editor is closed.
  SDL_IOStream* const log = SDL_IOFromFile(PathToText(folder / kLog).c_str(), "wb");
  const SDL_PropertiesID choices = SDL_CreateProperties();
  SDL_SetPointerProperty(choices, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, arguments.data());
  if (log) {
    SDL_SetNumberProperty(choices, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_REDIRECT);
    SDL_SetPointerProperty(choices, SDL_PROP_PROCESS_CREATE_STDOUT_POINTER, log);
    SDL_SetBooleanProperty(choices, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
  }
  SDL_Process* const process = SDL_CreateProcessWithProperties(choices);
  const std::string problemText = process ? "" : SDL_GetError();
  SDL_DestroyProperties(choices);
  if (log)
    SDL_CloseIO(log);
  if (!process) {
    Say("The game does not start: " + problemText, true);
    return false;
  }
  SDL_DestroyProcess(m_game); // only forgets an earlier one: that game goes on
  m_game = process;
  Say("The game starts with this level. Close it to come back.");
  return true;
}

void Session::SaveCopy() {
  const std::string& text = TextNow();
  if (IsBusy() || text.empty() || text == m_savedText || text == m_copiedText)
    return;
  std::string error;
  const std::string whole = m_project.Write();
  if (WriteWholeFile(CopyFile(), {whole.begin(), whole.end()}, error))
    m_copiedText = text;
  else
    Say(error, true);
}

void Session::PutCopyAside() {
  const fs::path earlier = m_folder / "earlier work.vexxedit";
  std::error_code problem;
  fs::rename(CopyFile(), earlier, problem);
  Say(problem ? "The copy stays at " + PathToText(CopyFile()) : "Your earlier work is in " + PathToText(earlier), static_cast<bool>(problem));
}

void Session::ForgetCopy() {
  std::error_code ignored;
  fs::remove(CopyFile(), ignored);
  m_copiedText.clear();
}

bool Session::IsSelected(Key key) const { return std::find(m_selected.begin(), m_selected.end(), key) != m_selected.end(); }

void Session::Select(std::vector<Key> keys) {
  m_selected = std::move(keys);
  point.reset();
}

void Session::Toggle(Key key) {
  if (std::erase(m_selected, key) == 0)
    m_selected.push_back(key);
  point.reset();
}

void Session::Say(std::string message, bool isProblem) {
  m_message = std::move(message);
  m_isProblem = isProblem;
}

} // namespace vexxed::editor

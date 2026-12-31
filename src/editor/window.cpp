#include "window.hpp"

#include "explorer/style.hpp"
#include "files/mods.hpp"
#include "files/tree_archive.hpp"
#include "installer/installer.hpp"

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <system_error>
#include <utility>

namespace vexxed::editor {

using explorer::Scale;
namespace fs = std::filesystem;

namespace {

constexpr float kBar = 52, kLeft = 300, kRight = 340, kFooter = 30; // of the layout
constexpr ImGuiWindowFlags kPanel = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                    ImGuiWindowFlags_NoBringToFrontOnFocus;
constexpr char kEnding[] = "vexxedit";

using Picked = std::promise<std::pair<std::string, std::string>>;

void SDLCALL Chosen(void* context, const char* const* paths, int) {
  const std::unique_ptr<Picked> promise(static_cast<Picked*>(context));
  promise->set_value({paths && paths[0] ? paths[0] : "", paths ? "" : SDL_GetError()});
}

void Hint(const char* text) {
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("%s", text);
}

bool Button(const char* name, bool isEnabled, const char* hint, bool isOn = false) {
  ImGui::BeginDisabled(!isEnabled);
  if (isOn)
    ImGui::PushStyleColor(ImGuiCol_Button, explorer::Selected);
  const bool isPressed = ImGui::Button(name);
  if (isOn)
    ImGui::PopStyleColor();
  ImGui::EndDisabled();
  Hint(hint);
  ImGui::SameLine();
  return isPressed;
}

void Gap() {
  ImGui::Dummy({8 * Scale(), 0});
  ImGui::SameLine();
}

bool Matches(const std::string& text, const char* filter) { return CleanFileName(text).find(CleanFileName(filter)) != std::string::npos; }

} // namespace

Window::Window(SDL_Window* window, fs::path folder) : m_window(window), m_folder(std::move(folder)), m_session(m_folder) {
  m_settings = explorer::ExplorerSettings::Load(m_folder / "editor.txt");
  if (char* const game = SDL_GetPrefPath("Vexxed", "Vexxed")) { // where the game keeps its files, see FindOrInstall
    const fs::path installed = TextToPath(game) / "game";
    SDL_free(game);
    if (installer::Installed(installed))
      m_installed = PathToText(installed);
  }
}

void Window::SaveSettings(int width, int height) {
  m_settings.windowWidth = width;
  m_settings.windowHeight = height;
  m_settings.Save(m_folder / "editor.txt");
}

static bool IsMap(const fs::path& path) {
  std::string ending = PathToText(path.extension());
  std::transform(ending.begin(), ending.end(), ending.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
  return ending == ".glb";
}

void Window::Open(const std::string& path) {
  if (IsMap(TextToPath(path))) {
    if (!m_session.LostMap().empty()) // the answer to the question where it is
      m_session.FindMap(TextToPath(path));
    else if (m_session.HasDisc())
      m_session.NewWorld(TextToPath(path));
    else
      m_session.Say("Open the game first, then the map.", true);
    return;
  }
  if (TextToPath(path).extension() == std::string(".") + kEnding) {
    if (m_session.HasDisc())
      Do([this, path] { m_session.OpenProject(TextToPath(path)); });
    else
      m_session.Say("Open the game first, then the project.", true);
    return;
  }
  Do([this, path] {
    m_type.clear();
    m_session.OpenDisc(path);
    m_settings.AddRecent(path);
    m_settings.Save(m_folder / "editor.txt");
    std::error_code ignored;
    m_offersCopy = fs::exists(m_session.CopyFile(), ignored);
  });
}

void Window::Do(const std::function<void()>& next) {
  if (!m_session.HasUnsaved())
    return next();
  m_next = next;
  m_asks = true;
}

void Window::Pick(Job job) {
  if (m_pick.valid())
    return;
  m_job = job;
  auto promise = std::make_unique<Picked>();
  m_pick = promise->get_future();
  static const SDL_DialogFileFilter kProjects{"Projects of the editor", kEnding}, kMaps{"Maps (glTF Binary)", "glb"}, kMusic{"Music (wav)", "wav"}, kPictures{"Pictures", "png;jpg;jpeg"};
  const bool isMap = job == Job::NewWorld || job == Job::OtherMap || job == Job::SolidMap || job == Job::LostMap || job == Job::OwnModel || job == Job::OtherOwnModel;
  const fs::path& file = m_session.ProjectFile();
  const std::string beside = file.empty() ? std::string() : PathToText(file.parent_path());
  const std::string folder = job == Job::OpenDisc || job == Job::OpenFolder ? m_settings.lastOpenFolder : job == Job::Export ? m_settings.lastExportFolder : beside;
  const char* const place = folder.empty() ? nullptr : folder.c_str();
  if (job == Job::OpenDisc)
    SDL_ShowOpenFileDialog(Chosen, promise.release(), m_window, nullptr, 0, place, false);
  else if (isMap)
    SDL_ShowOpenFileDialog(Chosen, promise.release(), m_window, &kMaps, 1, place, false);
  else if (job == Job::Music || job == Job::Picture)
    SDL_ShowOpenFileDialog(Chosen, promise.release(), m_window, job == Job::Music ? &kMusic : &kPictures, 1, place, false);
  else if (job == Job::OpenProject)
    SDL_ShowOpenFileDialog(Chosen, promise.release(), m_window, &kProjects, 1, place, false);
  else if (job == Job::SaveProject)
    SDL_ShowSaveFileDialog(Chosen, promise.release(), m_window, &kProjects, 1, file.empty() ? nullptr : PathToText(file).c_str());
  else
    SDL_ShowOpenFolderDialog(Chosen, promise.release(), m_window, place, false);
}

void Window::TakePick() {
  if (!m_pick.valid() || m_pick.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  const auto [path, error] = m_pick.get();
  const Job job = std::exchange(m_job, Job::None);
  if (!error.empty())
    m_session.Say(error, true);
  if (path.empty()) {
    if (job == Job::SaveProject)
      m_next = nullptr; // no saving, so nothing that waits for it
    return;
  }
  if (job == Job::OtherMap || job == Job::SolidMap) {
    if (const World* const world = m_session.OpenWorld()) {
      World changed = *world;
      (job == Job::OtherMap ? changed.map : changed.solid) = path;
      m_session.ChangeWorld(changed, job == Job::OtherMap ? "Another map" : "Map for the collision", 0);
    }
  } else if (job == Job::Music || job == Job::Picture) {
    if (const World* const world = m_session.OpenWorld()) {
      World changed = *world;
      (job == Job::Music ? changed.music : changed.picture) = path;
      m_session.ChangeWorld(changed, job == Job::Music ? "Own music" : "Picture for the menu", 0);
      m_session.Say(job == Job::Music ? "You hear it when you play." : "Players see it on the page of the worlds.");
    }
  } else if (job == Job::OwnModel) {
    vexxed::editor::OwnModel model;
    model.name = PathToText(TextToPath(path).stem());
    model.file = path;
    if (const std::string type = m_session.AddOwn(model); !type.empty()) {
      m_type = type;
      m_view.AddInFront(m_session, type);
      m_session.Say("The model stands in the level. Drag it from the list for more of them.");
    }
  } else if (job == Job::OtherOwnModel) {
    if (const auto own = m_session.Document() ? FindOwn(*m_session.Document(), m_pickFor) : std::nullopt) {
      auto model = own->model;
      model.file = path;
      ChangeOwnModel(*m_session.Document(), own->key, model, ++m_edit);
    }
  } else if (job == Job::LostMap) {
    m_session.FindMap(TextToPath(path));
  } else if (job == Job::OpenDisc || job == Job::OpenFolder || job == Job::OpenProject || job == Job::NewWorld) {
    Open(path);
  } else if (job == Job::Export) {
    m_settings.lastExportFolder = path;
    m_settings.Save(m_folder / "editor.txt");
    // A folder of its own, so that nothing else can be in the way
    m_session.Export(TextToPath(path) / FolderName(m_session.GetProject().name));
  } else if (job == Job::SaveProject) {
    fs::path file = TextToPath(path);
    if (file.extension() != std::string(".") + kEnding)
      file += std::string(".") + kEnding;
    if (m_session.ProjectFile().empty())
      m_session.GetProject().name = PathToText(file.stem());
    if (m_session.Save(file) && m_next)
      std::exchange(m_next, nullptr)();
    m_next = nullptr;
  }
}

void Window::TakeFingers(const SDL_Event& event) {
  if (event.type == SDL_EVENT_PINCH_UPDATE)
    m_view.Pinch(event.pinch.scale);
  if (event.type == SDL_EVENT_MOUSE_WHEEL)
    m_view.SetWheelTurned(event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED);
}

void Window::Save(bool asks) {
  if (asks || m_session.ProjectFile().empty()) {
    Pick(Job::SaveProject);
  } else {
    if (m_session.Save(m_session.ProjectFile()) && m_next)
      std::exchange(m_next, nullptr)();
    m_next = nullptr;
  }
}

void Window::Play(bool fromStart) {
  if (!m_session.Scene())
    return;
  const auto vexx = fromStart ? FindType(*m_session.Document(), kVexx) : std::nullopt;
  if (fromStart && !vexx)
    return m_session.Say("Vexx has no place where he starts.", true);
  if (!vexx)
    return static_cast<void>(m_session.Play(m_view.WhereToPlay(m_session), m_test));
  const NodePtr node = m_session.Document()->Find(*vexx);
  Vector feet = VectorOf(*node, "pos");
  feet[1] -= kVexxMiddle;
  m_session.Play({feet, VectorOf(*node, "rot")[1]}, m_test);
}

void Window::Delete() {
  LevelDocument* const document = m_session.Document();
  if (!document || !m_session.Scene() || m_session.Selected().empty())
    return;
  for (const Arena& arena : Arenas()) { // with all of a fight, its score goes too
    const auto there = ArenaIn(*document, arena);
    if (!there.empty() && std::all_of(there.begin(), there.end(), [&](Key key) { return m_session.IsSelected(key); })) {
      auto all = m_session.Selected();
      for (const Key key : ArenaIn(*document, arena, true))
        if (!m_session.IsSelected(key))
          all.push_back(key);
      m_session.Select(all);
    }
  }
  if (document->LinkedTo(m_session.Selected()).empty())
    document->Remove(m_session.Selected());
  else
    m_asksToDelete = true;
}

void Window::Duplicate() {
  LevelDocument* const document = m_session.Document();
  if (!document || !m_session.Scene() || m_session.Selected().empty())
    return;
  const auto copies = document->Duplicate(m_session.Selected());
  bool isRemembered = false;
  for (const Key key : copies) {
    const TextNode* const settings = document->Find(key)->Find("actor_variables");
    isRemembered = isRemembered || (settings && settings->Find("a_hii"));
  }
  m_session.Update();
  m_session.Select(copies);
  m_session.Say(isRemembered ? "The copy is remembered in the same place as the original: when one is taken, both count as taken. Change \"Saved as number\"."
                             : "The copy is at the same place. Pull it to where you want it.", isRemembered);
}

void Window::Shortcuts() {
  const auto pressed = [](ImGuiKeyChord keys) { return ImGui::Shortcut(keys, ImGuiInputFlags_RouteGlobal); };
  if (pressed(ImGuiMod_Ctrl | ImGuiKey_O))
    Pick(Job::OpenProject);
  LevelDocument* const document = m_session.Document();
  if (!document || !m_session.Scene())
    return;
  if (pressed(ImGuiMod_Ctrl | ImGuiKey_S))
    Save(false);
  if (pressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S))
    Save(true);
  if (pressed(ImGuiMod_Ctrl | ImGuiKey_P))
    Play();
  const ImGuiIO& io = ImGui::GetIO();
  const bool hasPopup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
  const bool hadPopup = std::exchange(m_hadPopup, hasPopup); // Esc has closed it before this: that is enough for one key
  if (io.WantTextInput || hasPopup || hadPopup)
    return;
  if (pressed(ImGuiMod_Ctrl | ImGuiKey_Z))
    document->Undo();
  if (pressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z) || pressed(ImGuiMod_Ctrl | ImGuiKey_Y))
    document->Redo();
  if (pressed(ImGuiMod_Ctrl | ImGuiKey_D))
    Duplicate();
  if (io.KeyCtrl || io.KeySuper || io.KeyAlt)
    return;
  if (ImGui::IsKeyPressed(ImGuiKey_Delete, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false))
    Delete();
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    if (m_view.brush)
      m_view.brush.reset();
    else if (m_view.drawnPath)
      m_view.drawnPath.reset();
    else if (m_view.spreading)
      m_view.spreading.reset();
    else
      m_session.Select({});
  }
  if (ImGui::IsKeyPressed(ImGuiKey_L, false))
    m_hasLists = !m_hasLists;
  if (ImGui::IsKeyPressed(ImGuiKey_F, false))
    m_view.Frame(m_session);
  if (ImGui::IsKeyPressed(ImGuiKey_G, false))
    m_view.PutOnGround(m_session);
  constexpr std::pair<ImGuiKey, Tool> kTools[] = {{ImGuiKey_1, Tool::Move}, {ImGuiKey_2, Tool::Turn}, {ImGuiKey_3, Tool::Scale}};
  for (const auto& [key, tool] : kTools)
    if (ImGui::IsKeyPressed(key, false))
      m_view.tool = tool;
}

void Window::LevelList() {
  ImGui::SetNextItemWidth(270 * Scale());
  const auto& levels = m_session.Levels();
  const auto open = std::find_if(levels.begin(), levels.end(), [&](const LevelEntry& level) { return level.file == m_session.Level(); });
  // Like data\\levels\\custom\\bob\\bob.atr
  const auto nameOf = [](const std::string& file) { return file.substr(file.find_last_of('\\') + 1, file.size() - file.find_last_of('\\') - 5); };
  const std::string shown = m_session.IsWorld() ? nameOf(m_session.Level()) : open == levels.end() ? "Choose a level" : open->label;
  if (!ImGui::BeginCombo("##level", shown.c_str(), ImGuiComboFlags_HeightLargest))
    return;
  if (ImGui::IsWindowAppearing())
    ImGui::SetKeyboardFocusHere();
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##filter", "Search", m_levelFilter, sizeof m_levelFilter);
  ImGui::BeginChild("Levels", {0, 380 * Scale()});
  std::string wanted;
  for (const auto& [file, level] : m_session.GetProject().levels)
    if (IsWorldName(file) && Matches(file, m_levelFilter) && ImGui::Selectable((nameOf(file) + "  (your world)").c_str(), file == m_session.Level()))
      wanted = file;
  if (!wanted.empty()) {
    m_session.OpenLevel(wanted);
    ImGui::CloseCurrentPopup();
  }
  for (const LevelEntry& level : levels) {
    if (!Matches(level.label, m_levelFilter))
      continue;
    const auto known = m_session.GetProject().levels.find(level.file);
    const bool isChanged = known != m_session.GetProject().levels.end() && known->second.document.IsChanged();
    ImGui::PushID(level.file.c_str());
    if (ImGui::Selectable((level.label + (isChanged ? "  (changed)" : "")).c_str(), level.file == m_session.Level())) {
      m_session.OpenLevel(level.file);
      ImGui::CloseCurrentPopup();
    }
    ImGui::PopID();
    Hint(level.file.c_str());
  }
  ImGui::EndChild();
  ImGui::EndCombo();
}

void Window::Tools() {
  LevelDocument* const document = m_session.Document();
  const bool isOpen = document && m_session.Scene();
  const bool hasChoice = isOpen && !m_session.Selected().empty();
  Gap();
  if (Button("Move", isOpen, "Move with the handles (1)", m_view.tool == Tool::Move))
    m_view.tool = Tool::Move;
  if (Button("Turn", isOpen, "Turn with the handles (2)", m_view.tool == Tool::Turn))
    m_view.tool = Tool::Turn;
  if (Button("Scale", isOpen, "Scale with the handles (3)", m_view.tool == Tool::Scale))
    m_view.tool = Tool::Scale;
  if (Button("To ground", hasChoice, "Puts what is selected on the ground below it (G)"))
    m_view.PutOnGround(m_session);
  if (Button("View", isOpen, "Grid, and what is shown"))
    ImGui::OpenPopup("View choices");
  if (ImGui::BeginPopup("View choices")) {
    ImGui::SeparatorText("Steps");
    for (const float step : {0.0f, 0.25f, 0.5f, 1.0f, 2.0f}) {
      if (ImGui::RadioButton(step == 0 ? "No grid" : (std::to_string(step).substr(0, 4) + " m").c_str(), m_view.grid == step))
        m_view.grid = step;
    }
    ImGui::Separator();
    for (const float step : {0.0f, 5.0f, 15.0f, 45.0f}) {
      if (ImGui::RadioButton(step == 0 ? "Turn freely" : ("Turn by " + std::to_string(static_cast<int>(step)) + " degrees").c_str(), m_view.turnStep == step))
        m_view.turnStep = step;
    }
    ImGui::Checkbox("Sides of blocks come together", &m_view.snapsToBlocks);
    ImGui::SeparatorText("Show");
    ImGui::Checkbox("Objects that are hidden at the start", &m_view.hasHidden);
    ImGui::Checkbox("Marks of what cannot be seen", &m_view.hasMarks);
    ImGui::BeginDisabled(!m_view.hasMarks);
    ImGui::Indent();
    for (std::size_t i = 0; i < kKinds; ++i)
      ImGui::Checkbox(InfoOf(static_cast<Kind>(i)).name, &m_view.shows[i]);
    ImGui::Unindent();
    ImGui::EndDisabled();
    ImGui::EndPopup();
  }
  ImGui::SameLine();
  Gap();
  if (Button("Undo", isOpen && document->CanUndo(), isOpen && document->CanUndo() ? ("Undo: " + document->UndoLabel()).c_str() : "Nothing to undo"))
    document->Undo();
  if (Button("Redo", isOpen && document->CanRedo(), isOpen && document->CanRedo() ? ("Redo: " + document->RedoLabel()).c_str() : "Nothing to redo"))
    document->Redo();
  Gap();
  if (Button("Save", isOpen, "Saves the project: only your changes, not the files of the game"))
    Save(false);
  if (Button("Export mod", isOpen && m_session.GetProject().IsChanged(), "Makes a folder that the game can use as a mod"))
    ImGui::OpenPopup("Export");
  if (ImGui::BeginPopup("Export")) {
    ImGui::PushTextWrapPos(360 * Scale());
    ImGui::TextUnformatted("Name of the mod");
    ImGui::PopTextWrapPos();
    char name[96]{};
    SDL_strlcpy(name, m_session.GetProject().name.c_str(), sizeof name);
    ImGui::SetNextItemWidth(360 * Scale());
    if (ImGui::InputText("##name", name, sizeof name))
      m_session.GetProject().name = name;
    for (const auto& [label, words] : {std::pair("Who has made it", &m_session.GetProject().author), std::pair("What it is, in one or two sentences", &m_session.GetProject().description)}) {
      ImGui::TextUnformatted(label);
      char line[256]{};
      SDL_strlcpy(line, words->c_str(), sizeof line);
      ImGui::SetNextItemWidth(360 * Scale());
      if (ImGui::InputText((std::string("##") + label).c_str(), line, sizeof line))
        *words = line;
    }
    ImGui::PushTextWrapPos(360 * Scale());
    ImGui::TextDisabled("Of a level of the game, the mod only has your changes. A world has the settings of its sky and lights from the game.");
    ImGui::PopTextWrapPos();
    if (ImGui::Button("Choose a folder...")) {
      Pick(Job::Export);
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
  ImGui::PushStyleColor(ImGuiCol_Button, explorer::Blue);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(146, 206, 255, 255));
  ImGui::PushStyleColor(ImGuiCol_Text, explorer::Base);
  ImGui::BeginDisabled(!isOpen);
  if (ImGui::Button("Play from here"))
    Play();
  ImGui::EndDisabled();
  ImGui::PopStyleColor(3);
  Hint("Starts the game with Vexx below the camera. Your saves stay as they are (Ctrl or Cmd + P)");
  ImGui::SameLine(0, 2 * Scale());
  ImGui::BeginDisabled(!isOpen);
  if (ImGui::ArrowButton("Test", ImGuiDir_Down))
    ImGui::OpenPopup("Test choices");
  ImGui::EndDisabled();
  Hint("What Vexx has in the test, and whether his way is shown afterwards");
  if (ImGui::BeginPopup("Test choices")) {
    TestChoices();
    ImGui::EndPopup();
  }
}

void Window::Bar() {
  if (Button("Lists", m_session.Scene() != nullptr, m_hasLists ? "Hides the lists at the left (L)" : "Shows the lists at the left (L)", m_hasLists))
    m_hasLists = !m_hasLists;
  if (Button("File", true, "Open the game or a project"))
    ImGui::OpenPopup("File menu");
  if (ImGui::BeginPopup("File menu")) {
    const bool canChange = !m_session.IsBusy();
    if (ImGui::MenuItem("New world from a map (.glb)...", nullptr, false, canChange && m_session.HasDisc()))
      Pick(Job::NewWorld);
    ImGui::Separator();
    if (ImGui::MenuItem("Open project...", nullptr, false, canChange))
      Pick(Job::OpenProject);
    if (ImGui::MenuItem("New project", nullptr, false, canChange))
      Do([this] { m_session.NewProject(); });
    if (ImGui::MenuItem("Save project as...", nullptr, false, m_session.Document() != nullptr))
      Save(true);
    ImGui::Separator();
    if (!m_installed.empty() && ImGui::MenuItem("Open the installed game", nullptr, false, canChange))
      Open(m_installed);
    if (ImGui::MenuItem("Open disc image...", nullptr, false, canChange))
      Pick(Job::OpenDisc);
    if (ImGui::MenuItem("Open game folder...", nullptr, false, canChange))
      Pick(Job::OpenFolder);
    ImGui::EndPopup();
  }
  ImGui::SameLine();
  LevelList();
  ImGui::SameLine();
  Tools();
}

void Window::Welcome() {
  const float x = ImGui::GetWindowWidth() / 2;
  ImGui::SetCursorPosY(ImGui::GetWindowHeight() * 0.3f);
  const auto line = [&](const std::string& text, int font, ImU32 color) {
    ImGui::PushFont(ImGui::GetIO().Fonts->Fonts[font]);
    ImGui::SetCursorPosX(x - ImGui::CalcTextSize(text.c_str()).x / 2);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color), "%s", text.c_str());
    ImGui::PopFont();
  };
  if (m_session.IsBusy()) {
    line(m_session.BusyWith() + "...", explorer::Large, explorer::Text);
    return;
  }
  line("Vexxed Level Editor", explorer::Large, explorer::Text);
  line("Open your copy of Vexx. It is only read, never changed.", explorer::Body, explorer::Muted);
  if (!m_session.Message().empty())
    line(m_session.Message(), explorer::Body, m_session.IsProblem() ? explorer::Red : explorer::Muted);
  ImGui::Dummy({0, 14 * Scale()});
  const float width = 340 * Scale();
  const auto button = [&](const std::string& text) {
    ImGui::SetCursorPosX(x - width / 2);
    return ImGui::Button(text.c_str(), {width, 0});
  };
  if (!m_installed.empty() && button("Open the installed game"))
    Open(m_installed);
  if (button("Open disc image..."))
    Pick(Job::OpenDisc);
  if (button("Open game folder..."))
    Pick(Job::OpenFolder);
  for (const std::string& path : m_settings.recent) {
    if (path != m_installed && button(explorer::FileName(path) + "##" + path))
      return Open(path); // changes the list
    Hint(path.c_str());
  }
}

void Window::Footer() {
  const std::string& message = m_session.Message();
  ImGui::AlignTextToFramePadding();
  const ImU32 color = m_session.IsProblem() ? explorer::Amber : explorer::Muted;
  ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color), "%s", m_session.IsBusy() ? (m_session.BusyWith() + "...").c_str() : message.c_str());
  const char* const help = "Click: select, then drag to move it     Drag: look around     WASD, Q, E: fly     Wheel, pinch: nearer     F: go to it";
  const float width = ImGui::CalcTextSize(help).x;
  if (ImGui::CalcTextSize(message.c_str()).x + width + 40 * Scale() < ImGui::GetWindowWidth()) {
    ImGui::SameLine(ImGui::GetWindowWidth() - width - 12 * Scale());
    ImGui::TextDisabled("%s", help);
  }
}

void Window::Questions() {
  if (std::exchange(m_wantsToClose, false))
    Do([this] { m_isDone = true; });
  if (std::exchange(m_asks, false))
    ImGui::OpenPopup("Unsaved changes");
  if (std::exchange(m_asksToDelete, false))
    ImGui::OpenPopup("Delete anyway?");
  if (m_offersCopy && !m_session.IsBusy() && m_session.HasDisc()) {
    m_offersCopy = false;
    ImGui::OpenPopup("Bring back your work?");
  }
  const auto begin = [](const char* name) {
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {18 * Scale(), 14 * Scale()});
    const bool isOpen = ImGui::BeginPopupModal(name, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
    return isOpen;
  };
  if (begin("Unsaved changes")) {
    ImGui::TextUnformatted("Your changes are not saved.");
    ImGui::Dummy({0, 6 * Scale()});
    if (ImGui::Button("Save")) {
      ImGui::CloseCurrentPopup();
      Save(false);
    }
    ImGui::SameLine();
    if (ImGui::Button("Do not save")) {
      ImGui::CloseCurrentPopup();
      m_session.ForgetCopy();
      if (m_next)
        std::exchange(m_next, nullptr)();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
      ImGui::CloseCurrentPopup();
      m_next = nullptr;
    }
    ImGui::EndPopup();
  }
  if (begin("Bring back your work?")) {
    ImGui::TextUnformatted("The editor was closed before the last changes were saved. There is a copy of them.");
    ImGui::Dummy({0, 6 * Scale()});
    if (ImGui::Button("Bring them back")) {
      ImGui::CloseCurrentPopup();
      m_session.OpenProject(m_session.CopyFile());
    }
    ImGui::SameLine();
    if (ImGui::Button("Not now")) {
      ImGui::CloseCurrentPopup();
      m_session.PutCopyAside();
    }
    ImGui::EndPopup();
  }
  if (!m_session.LostMap().empty() && !m_session.IsBusy() && !ImGui::IsPopupOpen("Where is the map?"))
    ImGui::OpenPopup("Where is the map?");
  if (begin("Where is the map?")) {
    ImGui::TextUnformatted("The map of this world is not where it was, or cannot be read:");
    ImGui::TextUnformatted(m_session.LostMap().c_str());
    ImGui::Dummy({0, 6 * Scale()});
    if (m_session.LostMap().empty() || m_session.IsBusy()) // it has been found
      ImGui::CloseCurrentPopup();
    ImGui::TextDisabled("Choose it, or drop it on the window.");
    if (ImGui::Button("Choose the file..."))
      Pick(Job::LostMap);
    ImGui::SameLine();
    if (ImGui::Button("Cancel")) {
      m_session.ForgetLostMap();
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
  if (begin("Delete anyway?")) {
    LevelDocument* const document = m_session.Document();
    const auto others = document ? document->LinkedTo(m_session.Selected()) : std::vector<Key>{};
    ImGui::TextUnformatted("Other objects have links to it, or follow it. What they do may stop working:");
    for (std::size_t i = 0; i < std::min<std::size_t>(others.size(), 8); ++i)
      ImGui::BulletText("%s", TitleOf(others[i]).c_str());
    ImGui::Dummy({0, 6 * Scale()});
    if (ImGui::Button("Delete")) {
      ImGui::CloseCurrentPopup();
      if (document)
        document->Remove(m_session.Selected());
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
      ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
}

void Window::Draw(float width, float height) {
  TakePick();
  m_session.Update();
  bool isNewWorld = false;
  if (m_session.JustOpened()) {
    auto start = m_session.Scene()->Start();
    if (const auto vexx = m_session.IsWorld() ? FindType(*m_session.Document(), kVexx) : std::nullopt)
      start = Level::Start{VectorOf(*m_session.Document()->Find(*vexx), "pos"), VectorOf(*m_session.Document()->Find(*vexx), "rot")[1]};
    m_view.Reset(*m_session.Scene(), start);
    m_ways.reset();
    isNewWorld = m_session.IsWorld();
  }
  constexpr double kCopyEvery = 30; // seconds
  if (ImGui::GetTime() - m_copyAt > kCopyEvery) {
    m_copyAt = ImGui::GetTime();
    m_session.SaveCopy();
  }
  const std::string title = std::string("Vexxed Level Editor") + (m_session.Level().empty() ? "" : " - " + m_session.GetProject().name + (m_session.HasUnsaved() ? " *" : ""));
  if (title != m_title && m_window)
    SDL_SetWindowTitle(m_window, title.c_str());
  m_title = title;

  const float s = Scale();
  const auto panel = [&](const char* name, float x, float y, float w, float h, ImU32 color, ImGuiWindowFlags more = 0) {
    ImGui::SetNextWindowPos({x, y});
    ImGui::SetNextWindowSize({w, h});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, color);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10 * s, 8 * s});
    // New windows with NoBringToFrontOnFocus begin behind all others.
    ImGui::Begin(name, nullptr, more & ImGuiWindowFlags_NoFocusOnAppearing ? (kPanel | more) & ~ImGuiWindowFlags_NoBringToFrontOnFocus : kPanel | more);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
  };
  if (!m_session.HasDisc()) {
    m_view.listsWidth = 0;
    m_view.Draw(m_session, {width, height});
    panel("Welcome", 0, 0, width, height, explorer::Base);
    Welcome();
    Questions();
    ImGui::End();
    return;
  }
  const float bar = kBar * s, footer = kFooter * s, left = m_hasLists ? kLeft * s : 0, right = kRight * s, middle = height - bar - footer;
  // The settings lie on top of the picture, so that nothing jumps when they come and go.
  panel("Picture window", left, bar, width - left, middle, 0, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse);
  Shortcuts();
  m_view.Update(m_session, {left, bar}, {width - left, middle}, s);
  if (m_session.IsBusy() || !m_session.Scene()) {
    const std::string text = m_session.IsBusy() ? m_session.BusyWith() + "..." : "Choose a level at the top";
    const ImVec2 size = ImGui::CalcTextSize(text.c_str());
    ImGui::GetWindowDrawList()->AddText({left + (width - left - size.x) / 2, bar + middle / 2}, explorer::Text, text.c_str());
  }
  ImGui::End();

  panel("Bar", 0, 0, width, bar, explorer::Base, ImGuiWindowFlags_NoScrollWithMouse);
  Bar();
  Questions();
  ImGui::End();
  m_view.listsWidth = left;
  if (m_hasLists) {
    panel("Lists", 0, bar, left, middle, 0, ImGuiWindowFlags_NoBackground); // see Previews
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {4 * s, ImGui::GetStyle().FramePadding.y}); // or there is no space for the names of all
    const bool hasTabs = m_session.Scene() && ImGui::BeginTabBar("Lists");
    ImGui::PopStyleVar();
    if (hasTabs) {
      if (ImGui::BeginTabItem("Objects")) {
        ObjectList();
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem("Add")) {
        Catalog();
        ImGui::EndTabItem();
      }
      if (m_session.OpenWorld() && ImGui::BeginTabItem("World", nullptr, isNewWorld ? ImGuiTabItemFlags_SetSelected : 0)) {
        WorldPanel();
        ImGui::EndTabItem();
      } else {
        m_view.brush.reset(); // painting is only possible with its choices
      }
      if (ImGui::BeginTabItem("Action")) {
        MechanicsPanel();
        ImGui::EndTabItem();
      }
      if (ImGui::BeginTabItem("Check")) {
        CheckPanel();
        ImGui::EndTabItem();
      }
      ImGui::EndTabBar();
    }
    ImGui::End();
  }
  if (m_session.Scene() && !m_session.Selected().empty()) {
    panel("Inspector", width - right, bar, right, middle, explorer::Panel, ImGuiWindowFlags_NoFocusOnAppearing);
    Inspector();
    ImGui::End();
  }
  panel("Footer", 0, height - footer, width, footer, explorer::Base, ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::SetCursorPosY(2 * s);
  Footer();
  ImGui::End();
  if (std::exchange(m_removesWorld, false))
    m_session.RemoveWorld();
  // The panels can have changed the level.
  m_session.Update();
  m_view.Draw(m_session, {width, height});
}

} // namespace vexxed::editor

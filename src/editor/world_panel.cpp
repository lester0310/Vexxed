// The settings of a world of the player's own, and the list of what is wrong with a level.
#include "window.hpp"

#include "explorer/style.hpp"
#include "files/mods.hpp"
#include "files/tree_archive.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <utility>

namespace vexxed::editor {

using explorer::Scale;
using namespace vector_math;

namespace {

void Hint(const char* text) {
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("%s", text);
}

void Label(const char* text) {
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(text);
  ImGui::SameLine(92 * Scale());
  ImGui::SetNextItemWidth(-1);
}

constexpr float kMuchDrawn = 0.8f; // of what fits into a frame

void Note(const std::string& text) {
  ImGui::PushTextWrapPos();
  ImGui::TextDisabled("%s", text.c_str());
  ImGui::PopTextWrapPos();
}

std::string FileOf(const std::string& path) { return path.substr(path.find_last_of("/\\") + 1); }

} // namespace

void Window::MapFields(const World& world) {
  const Session::Ground& ground = m_session.OpenGround();
  char title[64]{};
  SDL_strlcpy(title, world.title.c_str(), sizeof title);
  Label("Name");
  if (ImGui::InputText("##title", title, sizeof title)) {
    World named = world;
    named.title = title;
    m_session.ChangeWorld(named, "Name of the world", m_edit);
  }
  if (ImGui::IsItemActivated())
    ++m_edit;
  Hint("Players see it in the menu, on the page of the worlds");
  if (world.picture.empty()) {
    if (ImGui::Button("Picture for the menu..."))
      Pick(Job::Picture);
    Hint("A .png or .jpg file that players see on the page of the worlds");
  } else {
    Note("Picture: " + FileOf(world.picture));
    ImGui::SameLine();
    if (ImGui::SmallButton("Remove##picture")) {
      World changed = world;
      changed.picture.clear();
      return m_session.ChangeWorld(changed, "Picture for the menu", ++m_edit);
    }
  }
  ImGui::SeparatorText("Map");
  Note(FileOf(world.map) + ", " + std::to_string(ground.map->faces.size()) + " triangles");
  Hint(world.map.c_str());
  if (ImGui::Button("Read again")) {
    m_white.clear();
    m_session.OpenLevel(m_session.Level());
  }
  Hint("After you have changed the map in Blender. What you have painted stays where the map is the same");
  ImGui::SameLine();
  if (ImGui::Button("Other file..."))
    Pick(Job::OtherMap);
  ClearFields(world.map, *ground.map, world.clear, [&](std::set<std::string> clear) {
    World changed = world;
    changed.clear = std::move(clear);
    m_session.ChangeWorld(changed, "White is see-through", ++m_edit);
  });
  const Vector size = m_session.Scene()->High() - m_session.Scene()->Low();
  ImGui::Text("%.0f x %.0f m, %.0f m high", size[0], size[2], size[1]);
  World changed = world;
  Label("Scale");
  bool isChanged = ImGui::DragFloat("##scale", &changed.scale, world.scale * 0.005f, 0.00001f, 100000, "%.5g", ImGuiSliderFlags_AlwaysClamp);
  if (ImGui::IsItemActivated())
    ++m_edit;
  Label("Turn");
  isChanged = ImGui::DragFloat3("##turn", changed.turn.data(), 0.5f, 0, 0, "%.1f") || isChanged;
  if (ImGui::IsItemActivated())
    ++m_edit;
  Hint("For a map that lies on its side: 90 or -90 in the first box");
  Label("Move");
  isChanged = ImGui::DragFloat3("##move", changed.move.data(), 0.1f, 0, 0, "%.2f") || isChanged;
  if (ImGui::IsItemActivated())
    ++m_edit;
  if (isChanged && std::isfinite(changed.scale) && changed.scale > 0)
    m_session.MoveWorld(changed, m_movesObjects, "Place the map", m_edit);
  ImGui::Checkbox("Objects come along", &m_movesObjects);
  ImGui::Checkbox("Show Vexx and his jumps", &m_view.hasGuide);
  Hint("At the mouse: how large he is, and how high and far he jumps");
}

void Window::GoalFields() {
  LevelDocument& document = *m_session.Document();
  ImGui::SeparatorText("Start and goal");
  if (ImGui::Button("Start here")) {
    if (const auto place = m_view.InFront(m_session)) {
      const auto known = FindType(document, kVexx);
      const Vector middle = *place + Vector{0, kVexxMiddle, 0};
      const float degrees = std::remainder(m_view.Camera().degrees + 180, 360.0f);
      const Key key = known ? *known : document.Add(NewWorldObject(kVexx, "Vexx", middle), "Start", ++m_edit);
      document.Change({key}, [&](TextNode& node) {
        SetVector(node, "POS", middle);
        SetVector(node, "ROT", {0, degrees, 0});
      }, "Start", m_edit);
    } else {
      m_session.Say("There is no ground in the middle of the picture.", true);
    }
  }
  Hint("Puts Vexx on the ground in the middle of the picture. He looks where the camera looks");
  ImGui::SameLine();
  if (ImGui::Button("Play from the start"))
    Play(true);

  const std::size_t jars = CountType(document, kJar), shards = CountType(document, kShard);
  const auto count = [&](const char* name, std::size_t now, int most, const char* type) {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s: %zu of %d", name, now, most);
    ImGui::SameLine(170 * Scale());
    ImGui::PushID(type);
    if (ImGui::Button("Add one"))
      m_view.AddInFront(m_session, type);
    ImGui::PopID();
  };
  count("Soul jars", jars, kJars, kJar);
  count("Shards", shards, kShards, kShard);
  const auto heart = FindJarHeart(document);
  if (ImGui::Button(heart ? "Heart for six jars: go to" : "Add the heart for six jars")) {
    if (heart) {
      m_session.Select({*heart});
      m_view.Frame(m_session);
    } else if (const auto place = m_view.InFront(m_session)) {
      constexpr float kAbove = 1.2f;
      const Key key = PutJarHeart(document, m_view.FreeSpot(m_session, *place) + Vector{0, kAbove, 0}, ++m_edit);
      m_session.Update();
      m_session.Select({key});
    } else {
      m_session.Say("There is no ground in the middle of the picture.", true);
    }
  }
  Hint("It is hidden until Vexx has six soul jars. The links for that are made here");
}

std::optional<LevelDocument> Window::ChooseLevel(const char* label, const char* help) {
  std::string chosen;
  ImGui::SetNextItemWidth(-1);
  if (ImGui::BeginCombo((std::string("##") + label).c_str(), label)) {
    for (const LevelEntry& level : m_session.Levels())
      if (ImGui::Selectable((level.label + "##" + level.file).c_str()))
        chosen = level.file;
    ImGui::EndCombo();
  }
  Hint(help);
  return chosen.empty() ? std::nullopt : m_session.ReadOther(chosen);
}

void Window::SkyFields(const World& world) {
  LevelDocument& document = *m_session.Document();
  ImGui::SeparatorText("Sky, fog, music and time");
  if (const auto from = ChooseLevel("Sky, light and fog of...", "Takes them from a level of the game"))
    CopySky(document, *from, ++m_edit);
  if (const auto from = ChooseLevel("Music of...", "Takes it from a level of the game"))
    m_session.Say(CopyMusic(document, *from, ++m_edit) ? "The music is changed. You hear it when you play." : "That level has no music, so now this one has none.");
  Fog fog = FogOf(document);
  bool isChanged = ImGui::Checkbox("Fog", &fog.isOn);
  if (isChanged)
    ++m_edit;
  ImGui::BeginDisabled(!fog.isOn);
  const auto field = [&](const char* name, const auto& draw) {
    Label(name);
    isChanged = draw() || isChanged;
    if (ImGui::IsItemActivated())
      ++m_edit;
  };
  field("From, to", [&] { return ImGui::DragFloatRange2("##fog", &fog.begin, &fog.end, 1, 0, 5000, "%.0f m", "%.0f m", ImGuiSliderFlags_AlwaysClamp); });
  field("Colour", [&] { return ImGui::ColorEdit3("##color", fog.color.data(), ImGuiColorEditFlags_NoInputs); });
  ImGui::EndDisabled();
  if (isChanged)
    SetFog(document, fog, m_edit);
  Note("The fog is seen in the game, not here.");

  if (world.music.empty()) {
    if (ImGui::Button("Own music (.wav)..."))
      Pick(Job::Music);
    Hint("Repeated from its end to its start, instead of the music of the game");
  } else {
    Note("Music: " + FileOf(world.music));
    ImGui::SameLine();
    if (ImGui::SmallButton("Remove##music")) {
      World silent = world;
      silent.music.clear();
      return m_session.ChangeWorld(silent, "Own music", ++m_edit);
    }
  }
  if (TimeFields(world))
    return;

  bool hasLowest = world.lowest.has_value();
  World changed = world;
  if (ImGui::Checkbox("Vexx dies below", &hasLowest)) {
    changed.lowest = hasLowest ? std::optional(std::floor(m_session.Scene()->Low()[1]) - 5) : std::nullopt;
    m_session.ChangeWorld(changed, "Height of death", ++m_edit);
  }
  Hint("Without this, he dies 20 m below the lowest point of the map");
  if (hasLowest && world.lowest) {
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    const bool isMoved = ImGui::DragFloat("##lowest", &*changed.lowest, 0.2f, 0, 0, "%.1f m");
    if (ImGui::IsItemActivated())
      ++m_edit;
    if (isMoved)
      m_session.ChangeWorld(changed, "Height of death", m_edit);
  }
}

bool Window::TimeFields(const World& world) {
  World changed = world;
  bool hasHour = world.hour.has_value(), isChanged = false;
  if (ImGui::Checkbox("Begins at", &hasHour)) {
    changed.hour = hasHour ? std::optional(12.0f) : std::nullopt;
    isChanged = true;
    ++m_edit;
  }
  Hint("The hour when Vexx comes in. Else it is as late as in the level where he comes from");
  if (changed.hour) {
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    const auto minutes = static_cast<int>(std::lround(*changed.hour * 60));
    char shown[16];
    std::snprintf(shown, sizeof shown, "%02d:%02d", minutes / 60, minutes % 60);
    isChanged = ImGui::SliderFloat("##hour", &*changed.hour, 0, 23.9f, shown, ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput) || isChanged;
    if (ImGui::IsItemActivated())
      ++m_edit;
  }
  constexpr std::pair<float, const char*> kDays[] = {{-1, "90 minutes, as usual"}, {0, "The time stands still"}, {120, "2 minutes"}, {600, "10 minutes"}, {1800, "30 minutes"}};
  const float now = world.daySeconds.value_or(-1);
  const auto known = std::find_if(std::begin(kDays), std::end(kDays), [&](const auto& day) { return day.first == now; });
  Label("A day takes");
  if (ImGui::BeginCombo("##day", known != std::end(kDays) ? known->second : (std::to_string(std::lround(now)) + " seconds").c_str())) {
    for (const auto& [seconds, name] : kDays)
      if (ImGui::Selectable(name, seconds == now)) {
        changed.daySeconds = seconds < 0 ? std::nullopt : std::optional(seconds);
        isChanged = true;
        ++m_edit;
      }
    ImGui::EndCombo();
  }
  if (isChanged)
    m_session.ChangeWorld(changed, "Time of day", m_edit);
  return isChanged;
}

void Window::PaintFields(const World& world) {
  const Session::Ground& ground = m_session.OpenGround();
  ImGui::SeparatorText("Surfaces");
  bool paints = m_view.brush.has_value();
  if (ImGui::Checkbox("Paint with the mouse", &paints)) {
    m_view.brush = paints ? std::optional(m_brush) : std::nullopt;
    m_session.Select({});
  }
  ImGui::SameLine();
  ImGui::Checkbox("Show", &m_view.showsPaint);
  if (m_view.brush) {
    Note("Left button: paint. With Shift: erase. Right button: look around. Esc: done.");
    using Reach = View::Reach;
    constexpr std::pair<Reach, const char*> kReaches[] = {{Reach::Triangle, "Triangle"}, {Reach::Flat, "Flat area"}, {Reach::Material, "Material"}};
    for (const auto& [reach, name] : kReaches) {
      if (ImGui::RadioButton(name, m_view.brush->reach == reach))
        m_view.brush->reach = reach;
      if (reach != Reach::Material)
        ImGui::SameLine();
    }
    for (std::size_t i = 1; i < kSurfaces; ++i) {
      const auto surface = static_cast<Surface>(i);
      const SurfaceInfo& info = InfoOf(surface);
      const auto count = std::count(ground.surfaces.begin(), ground.surfaces.end(), surface);
      ImGui::ColorButton((std::string("##") + info.name).c_str(), ImGui::ColorConvertU32ToFloat4(IM_COL32(info.color[0], info.color[1], info.color[2], 255)), ImGuiColorEditFlags_NoTooltip,
                         {18 * Scale(), 18 * Scale()});
      ImGui::SameLine();
      if (ImGui::Selectable((std::string(info.name) + (count ? "  (" + std::to_string(count) + ")" : "")).c_str(), m_view.brush->surface == surface))
        m_view.brush->surface = surface;
      Hint(info.help);
    }
  }
  m_brush = m_view.brush.value_or(m_brush);
  if (ImGui::Button("Find ledges")) {
    World changed = world;
    const auto ledges = FindLedges(ground.Solid(), ground.surfaces, world.Place(), world.bothSides);
    for (const std::size_t face : ledges)
      changed.paint[ground.marks[face]] = Surface::Ledge;
    if (!ledges.empty())
      m_session.ChangeWorld(changed, "Find ledges", ++m_edit);
    m_view.showsPaint = true;
    m_session.Say(ledges.empty() ? "No more ledges were found." : std::to_string(ledges.size()) + " triangles are ledges now.");
  }
  Hint("Marks the ground above walls that are high enough, so that Vexx can hang on to its edge");
  ImGui::SameLine();
  ImGui::BeginDisabled(world.paint.empty());
  if (ImGui::Button("Erase all")) {
    World changed = world;
    changed.paint.clear();
    m_session.ChangeWorld(changed, "Erase all surfaces", ++m_edit);
  }
  ImGui::EndDisabled();
  bool bothSides = world.bothSides;
  if (ImGui::Checkbox("Solid from both sides", &bothSides)) {
    World changed = world;
    changed.bothSides = bothSides;
    m_session.ChangeWorld(changed, "Solid from both sides", ++m_edit);
  }
  Hint("If Vexx falls through the ground or walks through walls, because the map has them the wrong way around");
  if (world.solid.empty()) {
    if (ImGui::Button("Other map for the collision..."))
      Pick(Job::SolidMap);
    Hint("A simpler .glb file that nobody sees. Vexx only touches that one");
  } else {
    Note("Collision: " + FileOf(world.solid));
    ImGui::SameLine();
    if (ImGui::SmallButton("Remove")) {
      World changed = world;
      changed.solid.clear();
      m_session.ChangeWorld(changed, "Collision of the map itself", ++m_edit);
    }
  }
}

void Window::WorldPanel() {
  ImGui::BeginChild("World settings");
  // Every part can change the world, so each gets it as it is then.
  using Part = void (Window::*)(const World&);
  MapFields(World(*m_session.OpenWorld()));
  GoalFields();
  for (const Part part : {&Window::PaintFields, &Window::SkyFields}) {
    m_session.Update();
    if (const World* const world = m_session.OpenWorld())
      (this->*part)(World(*world));
  }
  ImGui::Separator();
  if (ImGui::Button("Remove this world..."))
    ImGui::OpenPopup("Remove");
  if (ImGui::BeginPopup("Remove")) {
    ImGui::TextUnformatted("All of its objects and its paint are lost. This cannot be undone.");
    if (ImGui::Button("Remove it")) {
      ImGui::CloseCurrentPopup();
      m_removesWorld = true; // when nothing uses it any more in this frame
    }
    ImGui::EndPopup();
  }
  ImGui::EndChild();
}

void Window::CheckPanel() {
  const LevelDocument& document = *m_session.Document();
  const std::pair now(m_session.Level(), document.Revision());
  if (m_checked != now && !ImGui::IsAnyMouseDown()) {
    m_checked = now;
    const Stage& stage = *m_session.Scene();
    m_problems = FindProblems(document, [&](const Vector& from, const Vector& along) -> std::optional<GroundHit> {
      const auto met = stage.HitGround({from, along});
      return met ? std::optional(GroundHit{met->distance, met->isBack}) : std::nullopt;
    });
    for (const std::string& level : LevelsBehind(document)) {
      const auto& known = m_session.Levels();
      if (IsWorldName(level) && !m_session.GetProject().levels.contains(level) && std::none_of(known.begin(), known.end(), [&](const LevelEntry& one) { return one.file == level; }))
        m_problems.push_back({Problem::Weight::Error, "A portal leads to " + level + ", which is not in this project", {}});
    }
  }
  ImGui::BeginChild("Problems");
  WaysCheck();
  ImGui::SeparatorText("The level");
  if (const float most = m_view.mostDrawn; most > kMuchDrawn) {
    ImGui::PushTextWrapPos();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(most > 1 ? explorer::Red : explorer::Amber), "%s",
                       most > 1 ? "There is too much to draw, so some models are missing. Use a map with fewer triangles, or fewer copies of large objects."
                                : "There is almost too much to draw. The game also needs room for Vexx, effects and menus.");
    ImGui::PopTextWrapPos();
    ImGui::Separator();
  } else if (m_problems.empty())
    Note(m_session.IsWorld() ? "Nothing is wrong." : "Nothing is wrong with what you have changed.");
  const auto share = [](float drawn) { return drawn > 1 ? std::string("more than all") : std::to_string(std::lround(drawn * 100)) + "%"; };
  Note("This view needs " + share(m_view.drawn) + " of what fits into a picture, the fullest one " + share(m_view.mostDrawn) + ".");
  Hint("Fly to where you see the most. The highest number since the level was opened stays");
  int number = 0;
  for (const Problem& problem : m_problems) {
    ImGui::PushID(number++);
    using Weight = Problem::Weight;
    const ImU32 color = problem.weight == Weight::Error ? explorer::Red : problem.weight == Weight::Warning ? explorer::Amber : explorer::Muted;
    ImGui::PushTextWrapPos();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color), "%s.", problem.text.c_str());
    ImGui::PopTextWrapPos();
    if (!problem.keys.empty() && ImGui::Button(problem.keys.size() == 1 ? "Show it" : "Select them")) {
      m_session.Select(problem.keys);
      if (problem.keys.size() == 1)
        m_view.Frame(m_session);
    }
    constexpr std::size_t kMost = 20;
    for (std::size_t i = 0; problem.keys.size() > 1 && i < std::min(problem.keys.size(), kMost); ++i) {
      ImGui::PushID(static_cast<int>(i));
      if (ImGui::Selectable(TitleOf(problem.keys[i]).c_str())) {
        m_session.Select({problem.keys[i]});
        m_view.Frame(m_session);
      }
      ImGui::PopID();
    }
    ImGui::PopID();
    ImGui::Separator();
  }
  ImGui::EndChild();
}

} // namespace vexxed::editor

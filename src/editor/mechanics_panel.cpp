// The panel for what moves, opens, leads somewhere or fights: each choice makes the objects and the links for it.
#include "window.hpp"

#include "explorer/style.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed::editor {

using explorer::Scale;
using namespace vector_math;

namespace {

constexpr float kRoom = 5; // meters, that a button or an arch needs

void Hint(const char* text) {
  if (*text && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("%s", text);
}

void Label(const char* text) {
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(text);
  ImGui::SameLine(92 * Scale());
  ImGui::SetNextItemWidth(-1);
}

void Note(const char* text) {
  ImGui::PushTextWrapPos();
  ImGui::TextDisabled("%s", text);
  ImGui::PopTextWrapPos();
}

template <class Choice> bool Choose(const char* label, Choice& now, std::size_t count) {
  bool isNew = false;
  Label(label);
  if (!ImGui::BeginCombo((std::string("##") + label).c_str(), InfoOf(now).name))
    return false;
  for (std::size_t i = 0; i < count; ++i) {
    const auto one = static_cast<Choice>(i);
    if (ImGui::Selectable(InfoOf(one).name, one == now)) {
      isNew = one != now;
      now = one;
    }
    Hint(InfoOf(one).help);
  }
  ImGui::EndCombo();
  return isNew;
}

} // namespace

float Window::HeightOf(const std::string& type) {
  const auto sample = m_session.Scene()->SampleOf(type);
  return sample ? -sample->low[1] : 0;
}

void Window::ZoneButtons() {
  ImGui::SeparatorText("Zones");
  const float width = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
  for (const Zone zone : {Zone::Trigger, Zone::Water, Zone::Updraft, Zone::Death, Zone::Camera}) {
    if (static_cast<int>(zone) % 2 == 1)
      ImGui::SameLine();
    if (ImGui::Button(InfoOf(zone).name, {width, 0})) {
      NewZone one;
      one.zone = zone;
      one.ground = m_view.NewSpot(m_session);
      if (zone == Zone::Updraft)
        one.size = {3, 8, 3};
      if (zone == Zone::Camera) {
        const Vector way = m_view.Camera().eye - (one.ground + Vector{0, 1, 0});
        one.toCamera = way;
        one.distance = std::clamp(Length(way), 4.0f, 25.0f);
      }
      m_session.Select({AddZone(*m_session.Document(), one, ++m_edit).front()});
      m_view.tool = Tool::Scale;
    }
    Hint(InfoOf(zone).help);
  }
  Note("They come where you look. Make them as large as you need with the handles.");
}

void Window::PuzzleFields() {
  ImGui::SeparatorText("Puzzle");
  LevelDocument& document = *m_session.Document();
  const auto keep = [&](std::vector<Key>& keys) { std::erase_if(keys, [&](Key key) { return !document.Find(key); }); };
  keep(m_puzzle.causes);
  keep(m_puzzle.results);
  const auto objects = [&](const char* label, std::vector<Key>& keys, const char* none) {
    ImGui::PushID(label);
    ImGui::BeginDisabled(m_session.Selected().empty());
    if (ImGui::Button("Use the selected"))
      keys = m_session.Selected();
    ImGui::EndDisabled();
    Hint("Choose objects in the level first. With Shift you can choose more than one");
    ImGui::SameLine();
    if (keys.empty())
      ImGui::TextDisabled("%s", none);
    else
      ImGui::TextUnformatted(keys.size() == 1 ? TitleOf(keys.front()).c_str() : (std::to_string(keys.size()) + " objects").c_str());
    if (!keys.empty()) {
      ImGui::SameLine();
      if (ImGui::SmallButton("x"))
        keys.clear();
    }
    ImGui::PopID();
  };
  if (Choose("When", m_puzzle.when, kWhens))
    m_puzzle.causes.clear();
  objects("causes", m_puzzle.causes, m_puzzle.when == When::Button ? "a new button" : m_puzzle.when == When::Zone ? "a new zone" : "none yet");
  if ((m_puzzle.when == When::Defeated || m_puzzle.when == When::Collected) && m_puzzle.causes.size() > 1) {
    Label("Enough are");
    const int all = static_cast<int>(m_puzzle.causes.size());
    int count = m_puzzle.count > 0 ? std::min(m_puzzle.count, all) : all;
    if (ImGui::SliderInt("##count", &count, 1, all))
      m_puzzle.count = count;
  }
  ImGui::Dummy({0, 4 * Scale()});
  if (Choose("Then", m_puzzle.then, kThens))
    m_puzzle.results.clear();
  objects("results", m_puzzle.results, "none yet");
  if (m_puzzle.then == Then::Open) {
    Label("Moves by");
    ImGui::DragFloat3("##move", m_puzzle.move.data(), 0.05f, 0, 0, "%.1f m");
    Hint("Along x, y and z. y is up");
    Label("In");
    ImGui::DragFloat("##seconds", &m_puzzle.seconds, 0.05f, 0, 60, "%.1f s", ImGuiSliderFlags_AlwaysClamp);
  }
  bool isTimed = m_puzzle.back > 0;
  if (ImGui::Checkbox("Only for some time", &isTimed))
    m_puzzle.back = isTimed ? 10.0f : 0.0f;
  Hint("Afterwards everything is as before, and it can be done again");
  if (isTimed) {
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::DragFloat("##back", &m_puzzle.back, 0.1f, 0.5f, 600, "%.1f s", ImGuiSliderFlags_AlwaysClamp);
  }
  if (ImGui::Button("Make it", {-1, 0})) {
    std::string error;
    const auto made = MakePuzzle(document, m_puzzle, m_view.FreeSpot(m_session, m_view.NewSpot(m_session), kRoom), [this](const std::string& type) { return HeightOf(type); }, error, ++m_edit);
    if (!made)
      return m_session.Say(error + ".", true);
    m_puzzle = {};
    m_view.tool = Tool::Move;
    m_session.Select(*made);
    m_session.Say("The puzzle is made. You see its links at the right when you select one of its objects.");
  }
}

void Window::PortalFields() {
  ImGui::SeparatorText("Ways to other levels");
  const auto nameOf = [this](const std::string& file) {
    const auto& all = m_session.Levels();
    const auto found = std::find_if(all.begin(), all.end(), [&](const LevelEntry& level) { return level.file == file; });
    const std::string name = file.substr(file.find_last_of('\\') + 1);
    return found != all.end() ? found->label : name.substr(0, name.rfind('.')) + "  (your world)";
  };
  std::string chosen;
  Label("Leads to");
  if (ImGui::BeginCombo("##level", m_portalLevel.empty() ? "Choose a level" : nameOf(m_portalLevel).c_str(), ImGuiComboFlags_HeightLarge)) {
    for (const auto& [file, level] : m_session.GetProject().levels)
      if (IsWorldName(file) && ImGui::Selectable((nameOf(file) + "##" + file).c_str(), file == m_portalLevel))
        chosen = file;
    for (const LevelEntry& level : m_session.Levels())
      if (ImGui::Selectable((level.label + "##" + level.file).c_str(), level.file == m_portalLevel))
        chosen = level.file;
    ImGui::EndCombo();
  }
  if (!chosen.empty()) {
    m_portalLevel = chosen;
    m_entrance = 0;
    const auto own = m_session.GetProject().levels.find(chosen);
    const auto other = own == m_session.GetProject().levels.end() ? m_session.ReadOther(chosen) : std::nullopt;
    m_entrances = other ? StartPointsOf(*other) : own != m_session.GetProject().levels.end() ? StartPointsOf(own->second.document) : std::vector<std::string>{};
  }
  const auto entrance = [&](int i) { return i == 0 ? std::string() : m_entrances[static_cast<std::size_t>(i - 1)]; };
  if (!m_entrances.empty()) {
    Label("Entrance");
    if (ImGui::BeginCombo("##entrance", m_entrance == 0 ? "The usual start" : entrance(m_entrance).c_str())) {
      for (int i = 0; i <= static_cast<int>(m_entrances.size()); ++i)
        if (ImGui::Selectable(((i == 0 ? "The usual start" : entrance(i)) + "##" + std::to_string(i)).c_str(), i == m_entrance))
          m_entrance = i;
      ImGui::EndCombo();
    }
  }
  LevelDocument& document = *m_session.Document();
  const float degrees = m_view.Camera().degrees;
  ImGui::BeginDisabled(m_portalLevel.empty());
  if (ImGui::Button("Add a portal", {-1, 0})) {
    m_view.tool = Tool::Move;
    m_session.Select(AddPortal(document, m_portalLevel, entrance(m_entrance), m_view.FreeSpot(m_session, m_view.NewSpot(m_session), kRoom), std::remainder(degrees, 360.0f),
                               [this](const std::string& type) { return HeightOf(type); }, ++m_edit));
  }
  ImGui::EndDisabled();
  Hint("A golden arch. Vexx goes to the other level when he walks through it");
  ImGui::SetNextItemWidth(130 * Scale());
  ImGui::InputText("##start", m_startName, sizeof m_startName);
  ImGui::SameLine();
  ImGui::BeginDisabled(!m_startName[0]);
  if (ImGui::Button("Add this entrance", {-1, 0})) {
    m_view.tool = Tool::Move;
    m_session.Select({AddStartPoint(document, m_startName, m_view.FreeSpot(m_session, m_view.NewSpot(m_session), kRoom), std::remainder(degrees + 180, 360.0f), ++m_edit)});
  }
  ImGui::EndDisabled();
  Hint("A place in this level where a portal of another one can lead");
}

void Window::ArenaButtons() {
  ImGui::SeparatorText("Bosses");
  LevelDocument& document = *m_session.Document();
  ImGui::Checkbox("On a round platform", &m_hasArenaPlatform);
  Hint("Without it, your map needs a flat place that is as wide as the ring. Who leaves it has lost the round");
  for (const Arena& arena : Arenas()) {
    ImGui::PushID(arena.name);
    const auto there = ArenaIn(document, arena);
    if (!there.empty()) {
      if (ImGui::Button((std::string("Select the ") + arena.name).c_str(), {-1, 0})) {
        m_view.tool = Tool::Move;
        m_session.Select(there);
        m_view.Frame(m_session);
      }
      Hint("Everything that belongs to the fight. Move or delete it only together");
    } else {
      ImGui::BeginDisabled(HasArena(document, arena));
      if (ImGui::Button(arena.name, {-1, 0})) {
        std::string error;
        const auto from = m_session.ReadOther(arena.level);
        if (from && AddArena(document, *from, arena, {m_view.NewSpot(m_session), m_hasArenaPlatform}, error, ++m_edit).empty()) {
          m_session.Say(error + ".", true);
        } else if (from) {
          m_view.tool = Tool::Move;
          m_session.Select(ArenaIn(document, arena));
          m_session.Say("The boss is here, with his ring, cameras and heart. Move them only together.");
        }
      }
      ImGui::EndDisabled();
      Hint((std::string(arena.help) + ".\nHis ring is " + std::to_string(static_cast<int>(arena.width)) + " m wide." + (HasArena(document, arena) ? "\nA level can have only one Sumo." : "")).c_str());
    }
    ImGui::PopID();
  }
}

void Window::MechanicsPanel() {
  ImGui::BeginChild("Mechanics");
  ZoneButtons();
  PuzzleFields();
  ImGui::SeparatorText("Movement");
  ImGui::Checkbox("Show how things move", &m_view.showsMovement);
  Hint("Everything that follows a path does so in the picture, too");
  Note("Select a platform and choose \"Give it a path\" at the right.");
  PortalFields();
  ArenaButtons();
  ImGui::EndChild();
}

} // namespace vexxed::editor

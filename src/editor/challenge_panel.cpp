// The panel parts for what happens on the way: messages, checkpoints, waves and races, what a test begins with, and the search for traps.
#include "window.hpp"

#include "explorer/style.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vexxed::editor {

using explorer::Scale;
using namespace vector_math;

namespace {

constexpr float kRoom = 5; // meters, that a new zone needs beside others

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

void Note(const char* text) {
  ImGui::PushTextWrapPos();
  ImGui::TextDisabled("%s", text);
  ImGui::PopTextWrapPos();
}

} // namespace

bool Window::ChosenObjects(const char* label, std::vector<Key>& keys, const char* none) {
  bool isNew = false;
  std::erase_if(keys, [&](Key key) { return !m_session.Document()->Find(key); });
  ImGui::PushID(label);
  ImGui::BeginDisabled(m_session.Selected().empty());
  if (ImGui::Button("Use the selected")) {
    keys = m_session.Selected();
    isNew = true;
  }
  ImGui::EndDisabled();
  Hint("Choose objects in the level first. With Shift you can choose more than one");
  ImGui::SameLine();
  if (keys.empty())
    ImGui::TextDisabled("%s", none);
  else
    ImGui::TextUnformatted(keys.size() == 1 ? TitleOf(keys.front()).c_str() : (std::to_string(keys.size()) + " objects").c_str());
  if (!keys.empty()) {
    ImGui::SameLine();
    if (ImGui::SmallButton("x")) {
      keys.clear();
      isNew = true;
    }
  }
  ImGui::PopID();
  return isNew;
}

bool Window::ThenFields(Then& then, std::vector<Key>& results) {
  Label("At the end");
  if (ImGui::BeginCombo("##then", InfoOf(then).name)) {
    for (std::size_t i = 0; i < kThens; ++i) {
      const auto one = static_cast<Then>(i);
      if (ImGui::Selectable(InfoOf(one).name, one == then))
        then = one;
      Hint(InfoOf(one).help);
    }
    ImGui::EndCombo();
  }
  return ChosenObjects("results", results, "nothing yet");
}

void Window::WayButtons() {
  ImGui::SeparatorText("On his way");
  LevelDocument& document = *m_session.Document();
  const float width = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2;
  const auto place = [&] { return m_view.FreeSpot(m_session, m_view.NewSpot(m_session), kRoom); };
  if (ImGui::Button("Checkpoint", {width, 0})) {
    m_view.tool = Tool::Move;
    m_session.Select({AddCheckpoint(document, place(), std::remainder(m_view.Camera().degrees + 180, 360.0f), ++m_edit)});
  }
  Hint("After his death, Vexx begins again in the last one that he has been in. He looks where you look now");
  ImGui::SameLine();
  if (ImGui::Button("Message", {width, 0})) {
    m_view.tool = Tool::Move;
    m_session.Select({AddMessage(document, {"Your text", 5}, place(), ++m_edit)});
  }
  Hint("A text that is shown when Vexx comes to this place");
}

void Window::MessageFields(const Entry& entry) {
  const auto known = MessageOf(*entry.node);
  if (!known)
    return;
  Message message = *known;
  ImGui::SeparatorText("Message");
  char text[512]{};
  SDL_strlcpy(text, message.text.c_str(), sizeof text);
  bool isChanged = ImGui::InputTextMultiline("##text", text, sizeof text, {-1, 70 * Scale()});
  if (ImGui::IsItemActivated())
    ++m_edit;
  message.text = text;
  Label("Seconds");
  isChanged = ImGui::DragFloat("##seconds", &message.seconds, 0.1f, 1, 60, "%.1f s", ImGuiSliderFlags_AlwaysClamp) || isChanged;
  if (ImGui::IsItemActivated())
    ++m_edit;
  if (ImGui::Checkbox("Only once", &message.isOnce)) {
    isChanged = true;
    ++m_edit;
  }
  if (isChanged)
    m_session.Document()->Change({entry.key}, [&](TextNode& node) { SetMessage(node, message); }, "Message", m_edit);
}

void Window::WavesFields() {
  if (!ImGui::CollapsingHeader("Waves of enemies"))
    return;
  ImGui::PushID("waves");
  LevelDocument& document = *m_session.Document();
  std::optional<std::size_t> removed;
  for (std::size_t i = 0; i < m_waves.waves.size(); ++i) {
    ImGui::PushID(static_cast<int>(i));
    std::erase_if(m_waves.waves[i], [&](Key key) { return !document.Find(key); });
    const std::size_t count = m_waves.waves[i].size();
    ImGui::Text("Wave %zu: %zu %s", i + 1, count, count == 1 ? "enemy" : "enemies");
    ImGui::SameLine();
    if (ImGui::SmallButton("Show"))
      m_session.Select(m_waves.waves[i]);
    ImGui::SameLine();
    if (ImGui::SmallButton("x"))
      removed = i;
    ImGui::PopID();
  }
  if (removed)
    m_waves.waves.erase(m_waves.waves.begin() + static_cast<std::ptrdiff_t>(*removed));
  ImGui::BeginDisabled(m_session.Selected().empty());
  if (ImGui::Button("The selected are the next wave", {-1, 0}))
    m_waves.waves.push_back(m_session.Selected());
  ImGui::EndDisabled();
  Hint("Put enemies into the level, and select them with Shift. Each wave appears when the one before is defeated");
  ImGui::Checkbox("Begins in a new zone", &m_waves.startsInZone);
  Hint("The zone is around the first wave. Without it, the first wave is there from the start");
  ThenFields(m_waves.then, m_waves.results);
  if (ImGui::Button("Make it", {-1, 0})) {
    std::string error;
    Vector middle = m_view.NewSpot(m_session);
    if (!m_waves.waves.empty() && !m_waves.waves.front().empty()) {
      const auto& first = m_waves.waves.front();
      middle = {};
      for (const Key key : first)
        middle = middle + VectorOf(*document.Find(key), "pos") * (1 / static_cast<float>(first.size()));
    }
    const auto made = MakeWaves(document, m_waves, middle, [this](const std::string& type) { return HeightOf(type); }, error, ++m_edit);
    if (made) {
      m_waves = {};
      m_view.tool = Tool::Move;
      if (!made->empty())
        m_session.Select(*made);
      m_session.Say("The waves are made. The enemies are hidden until their wave begins.");
    } else {
      m_session.Say(error + ".", true);
    }
  }
  ImGui::PopID();
}

// The rings are in a line from the start. This puts each of them over the ground there.
void Window::StandOnGround(const std::vector<Key>& rings) {
  constexpr float kFrom = 12, kAbove = 1.6f, kMost = 40;
  LevelDocument& document = *m_session.Document();
  for (const Key key : rings) {
    const NodePtr node = document.Find(key);
    const Vector place = VectorOf(*node, "pos");
    const auto met = IsOwnType(TypeOf(*node)) ? m_session.Scene()->HitGround({place + Vector{0, kFrom, 0}, {0, -1, 0}}) : std::nullopt;
    if (met && met->distance < kMost)
      document.Change({key}, [&](TextNode& one) { SetVector(one, "POS", place + Vector{0, kFrom - met->distance + kAbove, 0}); }, "Make a race", m_edit);
  }
}

void Window::RaceFields() {
  if (!ImGui::CollapsingHeader("Against the clock"))
    return;
  ImGui::PushID("race");
  if (ImGui::RadioButton("Through rings", !m_racesForPickups))
    m_racesForPickups = false;
  ImGui::SameLine();
  if (ImGui::RadioButton("Collect", m_racesForPickups))
    m_racesForPickups = true;
  Hint("Shards or other pickups. They are only there while the time runs");
  if (m_racesForPickups) {
    ChosenObjects("pickups", m_race.pickups, "none yet");
  } else {
    Label("Rings");
    ImGui::SliderInt("##rings", &m_race.rings, 1, 20, "%d", ImGuiSliderFlags_AlwaysClamp);
  }
  Label("Time");
  ImGui::DragFloat("##time", &m_race.seconds, 0.25f, 3, 599, "%.0f s", ImGuiSliderFlags_AlwaysClamp);
  ThenFields(m_race.then, m_race.results);
  if (ImGui::Button("Make it", {-1, 0})) {
    std::string error;
    Race race = m_race;
    if (!m_racesForPickups)
      race.pickups.clear();
    else if (race.pickups.empty())
      race.rings = 0; // so that it says what is missing
    const Matrix view = m_view.Camera().View();
    race.way = {-view[2][0], 0, -view[2][2]};
    const auto made = MakeRace(*m_session.Document(), race, m_view.FreeSpot(m_session, m_view.NewSpot(m_session), kRoom), error, ++m_edit);
    if (made) {
      if (!m_racesForPickups)
        StandOnGround(*made);
      m_race = {};
      m_view.tool = Tool::Move;
      m_session.Select(*made);
      m_session.Say(m_racesForPickups ? "Vexx starts the time in the new zone." : "Vexx starts the time in the new zone. Now move each ring to its place.");
    } else {
      m_session.Say(error + ".", true);
    }
  }
  ImGui::PopID();
}

void Window::TestChoices() {
  ImGui::TextDisabled("What Vexx has when you play from here");
  ImGui::SetNextItemWidth(150 * Scale());
  ImGui::SliderInt("Soul jars", &m_test.jars, 0, kJars, "%d", ImGuiSliderFlags_AlwaysClamp);
  Hint("With five, only one is missing for the heart");
  ImGui::SetNextItemWidth(150 * Scale());
  ImGui::SliderInt("Shards", &m_test.shards, 0, kShards, "%d", ImGuiSliderFlags_AlwaysClamp);
  ImGui::SetNextItemWidth(150 * Scale());
  ImGui::SliderInt("Hearts", &m_test.hearts, 0, 81, "%d", ImGuiSliderFlags_AlwaysClamp);
  ImGui::Checkbox("Nothing hurts him", &m_test.isSafe);
  ImGui::Checkbox("He can fly", &m_test.canFly);
  Hint("N turns flying on and off in the game");
  ImGui::Separator();
  ImGui::Checkbox("Show his way afterwards", &m_view.showsWalked);
  Hint("Green: on the ground. Yellow: in the air. Red: where he died");
  ImGui::BeginDisabled(m_session.Walked().empty());
  if (ImGui::Button("Forget his way"))
    m_session.ForgetWalked();
  ImGui::EndDisabled();
}

void Window::WaysCheck() {
  if (!m_session.OpenWorld())
    return;
  ImGui::SeparatorText("Can Vexx get everywhere?");
  const std::pair now(m_session.Level(), m_session.Document()->Revision());
  if (ImGui::Button("Look for traps", {-1, 0})) {
    m_session.Update();
    m_ways = m_session.FindWays();
    m_waysOf = now;
    m_view.traps.clear();
    m_view.trapWidth = m_ways->width;
    for (const Reach::Trap& trap : m_ways->traps)
      m_view.traps.insert(m_view.traps.end(), trap.places.begin(), trap.places.end());
  }
  Hint("Finds places that he cannot leave again, and pickups that are out of his reach. It is an estimate");
  if (!m_ways || m_waysOf.first != now.first)
    return;
  if (m_waysOf != now)
    Note("The level has changed since then.");
  if (!m_ways->hasStart)
    return Note("There is no ground under the place where Vexx starts.");
  if (m_ways->traps.empty() && m_ways->unreached.empty())
    return Note("He can leave every place that he can reach, and gets to all pickups.");
  int number = 0;
  constexpr std::size_t kMost = 30;
  for (std::size_t i = 0; i < std::min(m_ways->traps.size(), kMost); ++i) {
    const Reach::Trap& trap = m_ways->traps[i];
    ImGui::PushID(number++);
    if (ImGui::Selectable(("He cannot leave this place: " + std::to_string(std::lround(trap.area)) + " square meters").c_str()))
      m_view.LookAt(trap.middle, std::clamp(std::sqrt(trap.area) * 1.5f + 8, 10.0f, 80.0f));
    ImGui::PopID();
  }
  for (std::size_t i = 0; i < std::min(m_ways->unreached.size(), kMost); ++i) {
    const Key key = m_ways->unreached[i];
    if (!m_session.Document()->Find(key))
      continue;
    ImGui::PushID(number++);
    if (ImGui::Selectable(("Perhaps out of reach: " + TitleOf(key)).c_str())) {
      m_session.Select({key});
      m_view.Frame(m_session);
    }
    ImGui::PopID();
  }
  if (!m_ways->traps.empty()) {
    if (ImGui::SmallButton("Hide the red marks"))
      m_view.traps.clear();
    Hint("A death zone, an updraft or a wall to climb helps against a trap");
  }
}

} // namespace vexxed::editor

// Placing many objects with one pull of the mouse, and sides of blocks that come together.
#include "view.hpp"

#include "own_models.hpp"
#include "world_objects.hpp"

#include <aurora/imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <utility>

namespace vexxed::editor {

using namespace vector_math;

std::vector<Vector> View::SpreadPlaces(Session& session) const {
  if (!m_spreadFrom || !m_spreadTo)
    return {};
  auto out = SpreadOut(spreading->spread, *m_spreadFrom, *m_spreadTo, static_cast<std::size_t>(spreading->count), m_gesture);
  for (Vector& place : out) {
    // The floor that is near first, or it would be the roof above it. Else the hill that the line goes through
    constexpr float kNear = 1.5f, kFar = 60;
    for (const float above : {kNear, kFar}) {
      const Ray down{place + Vector{0, above, 0}, {0, -1, 0}};
      if (const auto met = session.Scene()->PointAt(down, false); met && met->distance < above * 2) {
        place[1] = down.At(met->distance)[1];
        break;
      }
    }
  }
  return out;
}

void View::PullSpread(Session& session, bool isHovered) {
  const ImGuiIO& io = ImGui::GetIO();
  m_hovered = {};
  m_part = Handles::Part::None;
  if (isHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    m_from = MouseNow();
    m_spreadFrom = SurfaceAt(session, m_from, {});
    m_doing = m_spreadFrom ? Doing::Pulling : Doing::Looking;
    ++m_gesture;
  }
  if (m_doing == Doing::Pulling && io.MouseDown[0]) {
    if (const auto surface = SurfaceAt(session, MouseNow(), {}))
      m_spreadTo = surface;
    return;
  }
  if (io.MouseDown[0])
    return;
  const bool wasPulled = std::exchange(m_doing, Doing::Nothing) == Doing::Pulling && m_spreadFrom && m_spreadTo;
  const auto places = wasPulled ? SpreadPlaces(session) : std::vector<Vector>{};
  const float way = wasPulled ? Length(*m_spreadTo - *m_spreadFrom) : 0;
  m_spreadFrom.reset();
  m_spreadTo.reset();
  constexpr float kLeast = 0.3f; // meters. Less is only a click
  if (way > kLeast)
    PutSpread(session, places);
}

void View::PutSpread(Session& session, const std::vector<Vector>& places) {
  LevelDocument& document = *session.Document();
  const std::string& type = spreading->type;
  if (type.empty() || type.starts_with(kGroupMark) || type == kVexx || places.empty())
    return;
  const std::string label = LabelIn(document, type);
  std::mt19937 random(m_gesture);
  Vector middle{};
  for (const Vector& place : places)
    middle = middle + place * (1.0f / static_cast<float>(places.size()));
  const auto make = [&](const Vector& foot) {
    std::vector<TextNode> out;
    for (const Vector& place : places) {
      TextNode node = session.OpenWorld() ? NewWorldObject(type, label, place - foot) : NewObject(type, label, place - foot);
      SetVector(node, "SCALE", UsualScale(document, type));
      constexpr float kToDegrees = 180 / 3.14159265f;
      if (spreading->spread == Spread::Circle) // they look to the middle; at 0 degrees that is towards smaller z
        SetVector(node, "ROT", {0, std::atan2(place[0] - middle[0], place[2] - middle[2]) * kToDegrees, 0});
      if (spreading->spread == Spread::Scatter)
        SetVector(node, "ROT", {0, static_cast<float>(random() % 360), 0});
      out.push_back(std::move(node));
    }
    return out;
  };
  const std::string step = "Add " + std::to_string(places.size()) + " x " + label;
  auto keys = document.Insert(make({}), step);
  session.Update(); // loads the model, which tells how high it stands
  if (const Stage::Thing* const thing = session.Scene()->Find(keys.front())) {
    const Vector foot = FootOf(*thing);
    document.Undo(); // the same step for the undo list
    keys = document.Insert(make(foot), step);
    session.Update();
  }
  session.Select(keys);
}

void View::DrawSpread(Session& session, ImDrawList& list) const {
  constexpr ImU32 kColor = IM_COL32(255, 225, 90, 255);
  const Spot mouse = MouseNow();
  const auto places = SpreadPlaces(session);
  for (const Vector& place : places) {
    DrawLine(list, place, place + Vector{0, 0.8f, 0}, kColor, 2);
    if (const auto spot = m_lens.Project(place))
      list.AddCircleFilled({(*spot)[0], (*spot)[1]}, 4 * m_scale, kColor);
  }
  if (!ImGui::IsWindowHovered())
    return;
  char text[128];
  if (places.empty())
    std::snprintf(text, sizeof text, "%s. Esc: done", InfoOf(spreading->spread).help);
  else
    std::snprintf(text, sizeof text, "%d, %.1f m%s", spreading->count, static_cast<double>(Length(*m_spreadTo - *m_spreadFrom)), spreading->spread == Spread::Row ? "" : " from the middle");
  DrawCaption(list, {mouse[0] + 16 * m_scale, mouse[1] + 12 * m_scale}, text);
}

void View::MeasureSides(Session& session) {
  m_moved.reset();
  m_sides.clear();
  if (!snapsToBlocks || tool != Tool::Move || session.point)
    return;
  const auto isBlock = [](const Stage::Thing& thing) { return !thing.IsMarker() && (thing.kind == Kind::Own || thing.kind == Kind::Platform); };
  for (const auto& [key, thing] : session.Scene()->Things()) {
    if (!isBlock(thing))
      continue;
    if (!session.IsSelected(key)) {
      m_sides.push_back({thing.low, thing.high});
      continue;
    }
    if (!m_moved)
      m_moved = Box{thing.low, thing.high};
    for (std::size_t i = 0; i < 3; ++i) {
      m_moved->low[i] = std::min(m_moved->low[i], thing.low[i]);
      m_moved->high[i] = std::max(m_moved->high[i], thing.high[i]);
    }
  }
}

Vector View::SnapSides(const Vector& way, const std::array<bool, 3>& axes) const {
  if (!m_moved || m_sides.empty())
    return way;
  constexpr float kReach = 10; // points of the screen, but never more than this many meters:
  constexpr float kMost = 0.6f;
  const Box moved{m_moved->low + way, m_moved->high + way};
  return way + SnapToBoxes(moved, m_sides, axes, std::min(kReach * m_scale * m_lens.SizeOfPoint((moved.low + moved.high) * 0.5f), kMost));
}

} // namespace vexxed::editor

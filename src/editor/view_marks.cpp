// The lines and marks on top of the level: triggers, paths, boxes around what is selected, and the handles.
#include "view.hpp"

#include <aurora/imgui.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace vexxed::editor {

using namespace vector_math;

namespace {

constexpr float kFarMarks = 140, kFarShapes = 60; // metres, for marks and for the edges of triggers

ImU32 ColorOf(Kind kind, float strength) {
  const auto& c = InfoOf(kind).color;
  return IM_COL32(c[0], c[1], c[2], static_cast<int>(255 * std::clamp(strength, 0.0f, 1.0f)));
}

constexpr ImU32 kSelected = IM_COL32(100, 181, 255, 255), kPicked = IM_COL32(255, 255, 255, 150), kShade = IM_COL32(0, 0, 0, 150);

} // namespace

void View::DrawLine(ImDrawList& list, const Vector& a, const Vector& b, unsigned color, float width) const {
  // What is behind the camera must be cut off, or the line would go to the wrong side.
  constexpr float kNear = 0.1f;
  const float depthA = m_lens.DepthOf(a), depthB = m_lens.DepthOf(b);
  if (depthA < kNear && depthB < kNear)
    return;
  const Vector cut = depthA < kNear || depthB < kNear ? a + (b - a) * ((kNear - depthA) / (depthB - depthA)) : Vector{};
  const auto from = m_lens.Project(depthA < kNear ? cut : a), to = m_lens.Project(depthB < kNear ? cut : b);
  if (from && to)
    list.AddLine({(*from)[0], (*from)[1]}, {(*to)[0], (*to)[1]}, color, width * m_scale);
}

void View::DrawCaption(ImDrawList& list, const Spot& at, const std::string& text) const {
  const ImVec2 size = ImGui::CalcTextSize(text.c_str());
  const float edge = 5 * m_scale;
  list.AddRectFilled({at[0] - edge, at[1] - edge / 2}, {at[0] + size.x + edge, at[1] + size.y + edge / 2}, IM_COL32(16, 21, 29, 225), edge);
  list.AddText({at[0], at[1]}, IM_COL32(239, 244, 250, 255), text.c_str());
}

void View::DrawBox(ImDrawList& list, const Stage& stage, const Stage::Thing& thing, unsigned color) const {
  for (const Stage::Piece& piece : thing.pieces) {
    const auto corners = stage.Corners(piece);
    for (std::size_t i = 0; i < 8; ++i)
      for (const std::size_t bit : {1, 2, 4})
        if ((i & bit) == 0)
          DrawLine(list, corners[i], corners[i | bit], color, 1.5f);
  }
}

void View::DrawShape(ImDrawList& list, const Stage::Thing& thing, unsigned color) const {
  const auto at = [&](float x, float y, float z) { return Transform(thing.shapePlace, {x, y, z}); };
  if (thing.shape == Stage::Shape::Box) {
    for (const float a : {-0.5f, 0.5f})
      for (const float b : {-0.5f, 0.5f}) {
        DrawLine(list, at(-0.5f, a, b), at(0.5f, a, b), color, 1);
        DrawLine(list, at(a, -0.5f, b), at(a, 0.5f, b), color, 1);
        DrawLine(list, at(a, b, -0.5f), at(a, b, 0.5f), color, 1);
      }
    return;
  }
  constexpr int kSteps = 24;
  for (int i = 0; i < kSteps; ++i) {
    const float turn = 2 * std::numbers::pi_v<float> / kSteps;
    const float c0 = std::cos(static_cast<float>(i) * turn) / 2, s0 = std::sin(static_cast<float>(i) * turn) / 2;
    const float c1 = std::cos(static_cast<float>(i + 1) * turn) / 2, s1 = std::sin(static_cast<float>(i + 1) * turn) / 2;
    if (thing.shape == Stage::Shape::Ball) {
      DrawLine(list, at(c0, s0, 0), at(c1, s1, 0), color, 1);
      DrawLine(list, at(c0, 0, s0), at(c1, 0, s1), color, 1);
      DrawLine(list, at(0, c0, s0), at(0, c1, s1), color, 1);
    } else {
      DrawLine(list, at(c0, -0.5f, s0), at(c1, -0.5f, s1), color, 1);
      DrawLine(list, at(c0, 0.5f, s0), at(c1, 0.5f, s1), color, 1);
      if (i % (kSteps / 4) == 0)
        DrawLine(list, at(c0, -0.5f, s0), at(c0, 0.5f, s0), color, 1);
    }
  }
}

void View::DrawWay(Session& session, ImDrawList& list, Key key, const Stage::Thing& thing) const {
  const bool isSelected = session.IsSelected(key);
  const ImU32 color = isSelected ? kSelected : ColorOf(Kind::Path, 0.4f);
  for (std::size_t i = 1; i < thing.way.size(); ++i)
    DrawLine(list, thing.way[i - 1], thing.way[i], color, isSelected ? 2.5f : 1.5f);
  const auto points = PointsOf(*thing.node);
  for (std::size_t i = 0; i < points.size(); ++i) {
    const auto spot = m_lens.Project(points[i]);
    if (!spot)
      continue;
    const bool isPoint = isSelected && session.point == i;
    list.AddCircleFilled({(*spot)[0], (*spot)[1]}, (isPoint ? 7 : 5) * m_scale, kShade);
    list.AddCircleFilled({(*spot)[0], (*spot)[1]}, (isPoint ? 5.5f : 3.5f) * m_scale, isPoint ? kPicked | IM_COL32_A_MASK : color);
    if (isSelected)
      list.AddText({(*spot)[0] + 8 * m_scale, (*spot)[1] - 8 * m_scale}, kSelected, std::to_string(i + 1).c_str());
  }
}

void View::FindCovered(const Stage& stage, unsigned revision) {
  constexpr int kEach = 24; // in one frame, so that this costs little time
  const auto& things = stage.Things();
  if (m_testedView != m_lens.view || m_testedRevision != revision) {
    m_testedView = m_lens.view;
    m_testedRevision = revision;
    m_untested = things.size();
  }
  auto next = things.upper_bound(m_lastTested);
  int tested = 0;
  for (; m_untested > 0 && tested < kEach; --m_untested, ++next) {
    if (next == things.end())
      next = things.begin();
    const auto& [key, thing] = *next;
    m_lastTested = key;
    const Vector way = thing.place - m_camera.eye;
    const float distance = Length(way);
    if (!thing.IsMarker() || thing.kind == Kind::Path || distance > kFarMarks || distance < 1 || !m_lens.Project(thing.place))
      continue;
    constexpr float kNear = 0.5f; // marks often stand on the ground
    const auto met = stage.PointAt({m_camera.eye, way * (1 / distance)}, false);
    m_covered[key] = met && met->distance < distance - kNear;
    ++tested;
  }
}

void View::DrawMarks(Session& session, ImDrawList& list) {
  const Stage& stage = *session.Scene();
  const LevelDocument& document = *session.Document();
  FindCovered(stage, document.Revision());
  for (const auto& [key, thing] : stage.Things()) {
    const bool isSelected = session.IsSelected(key), isShown = hasMarks && shows[static_cast<std::size_t>(thing.kind)];
    if (!isSelected && !isShown)
      continue;
    if (thing.kind == Kind::Path) {
      if (isSelected || Length(thing.place - m_camera.eye) < 2 * kFarMarks)
        DrawWay(session, list, key, thing);
      continue;
    }
    const float distance = Length(thing.place - m_camera.eye);
    const auto covered = m_covered.find(key);
    const float behind = covered != m_covered.end() && covered->second ? 0.18f : 1;
    const float strength = isSelected ? 1 : (1.15f - distance / kFarMarks) * behind;
    if (thing.shape != Stage::Shape::None && (isSelected || distance < kFarShapes))
      DrawShape(list, thing, isSelected ? kSelected : ColorOf(thing.kind, (1 - distance / kFarShapes) * 0.4f * std::max(behind, 0.4f)));
    if (!thing.IsMarker() || strength <= 0)
      continue;
    if (const auto spot = m_lens.Project(thing.place)) {
      const float size = std::clamp(90 / std::max(distance, 1.0f), 3.5f, 6.5f) * m_scale;
      const ImVec2 at{(*spot)[0], (*spot)[1]};
      list.AddCircleFilled(at, size + 1.5f * m_scale, IM_COL32(0, 0, 0, static_cast<int>(130 * std::min(strength, 1.0f))));
      list.AddCircleFilled(at, size, isSelected ? kSelected : ColorOf(thing.kind, strength));
    }
  }
  for (const Key key : session.Selected()) {
    const Stage::Thing* const thing = stage.Find(key);
    if (!thing)
      continue;
    DrawBox(list, stage, *thing, kSelected);
    // What it follows, from where it stands: a path without fixed places only gives the way.
    if (const TextNode* const id = thing->node->Find("pathid")) {
      const auto path = document.FindId(static_cast<long long>(id->Number()));
      const Stage::Thing* const way = path ? stage.Find(*path) : nullptr;
      if (way && way->way.size() > 1) {
        const Vector shift = IsAbsolutePath(*way->node) ? Vector{} : thing->place - way->way.front();
        for (std::size_t i = 1; i < way->way.size(); ++i)
          DrawLine(list, way->way[i - 1] + shift, way->way[i] + shift, kSelected, 2);
      }
    }
  }
  const Stage::Thing* const hovered = m_hovered.key ? stage.Find(*m_hovered.key) : nullptr;
  if (hovered && m_doing == Doing::Nothing) {
    if (!session.IsSelected(*m_hovered.key))
      DrawBox(list, stage, *hovered, kPicked);
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    DrawCaption(list, {mouse.x + 16 * m_scale, mouse.y + 12 * m_scale}, hovered->title + (session.IsSelected(*m_hovered.key) ? "  (drag to move)" : ""));
  }
}

void View::DrawHandles(Session& session, ImDrawList& list) const {
  const auto place = Middle(session);
  const auto middle = place ? m_lens.Project(*place) : std::nullopt;
  if (!middle || m_doing == Doing::Dragging)
    return;
  constexpr ImU32 kColors[] = {IM_COL32(255, 95, 95, 255), IM_COL32(120, 225, 110, 255), IM_COL32(95, 150, 255, 255)};
  constexpr ImU32 kTaken = IM_COL32(255, 225, 90, 255);
  const float length = m_lens.SizeOfPoint(*place) * Handles::kLength;
  const Axes axes = HandleAxes(session);
  for (std::size_t axis = 0; axis < 3; ++axis) {
    const bool isTaken = m_part == static_cast<Handles::Part>(static_cast<int>(Handles::Part::X) + static_cast<int>(axis));
    const ImU32 color = isTaken ? kTaken : kColors[axis];
    if (tool == Tool::Turn) {
      const auto circle = Handles::Circle(*place, axis, length);
      for (std::size_t i = 1; i < circle.size(); ++i)
        DrawLine(list, circle[i - 1], circle[i], color, isTaken ? 3.5f : 2.2f);
      continue;
    }
    const Vector end = *place + axes[axis] * length;
    DrawLine(list, *place, end, color, isTaken ? 4.5f : 3);
    const auto tip = m_lens.Project(end);
    if (!tip)
      continue;
    const float size = 5.5f * m_scale;
    if (tool == Tool::Scale) {
      list.AddRectFilled({(*tip)[0] - size, (*tip)[1] - size}, {(*tip)[0] + size, (*tip)[1] + size}, color);
    } else {
      const float x = (*tip)[0] - (*middle)[0], y = (*tip)[1] - (*middle)[1], way = std::max(std::hypot(x, y), 0.01f);
      const float dx = x / way * size, dy = y / way * size;
      list.AddTriangleFilled({(*tip)[0] + 2 * dx, (*tip)[1] + 2 * dy}, {(*tip)[0] - dy, (*tip)[1] + dx}, {(*tip)[0] + dy, (*tip)[1] - dx}, color);
    }
  }
  if (tool != Tool::Turn)
    list.AddCircleFilled({(*middle)[0], (*middle)[1]}, 5.5f * m_scale, m_part == Handles::Part::All ? kTaken : IM_COL32(240, 240, 240, 255));
}

} // namespace vexxed::editor

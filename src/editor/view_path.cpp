// Drawing the points of a path in the picture, and showing how things move on their paths.
#include "view.hpp"

#include "path_edit.hpp"

#include <aurora/imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace vexxed::editor {

using namespace vector_math;

std::optional<Vector> View::NextPoint(Session& session) const {
  const Stage& stage = *session.Scene();
  const NodePtr node = session.Document()->Find(*drawnPath);
  const auto points = node ? PointsOf(*node) : std::vector<Vector>{};
  if (points.empty())
    return std::nullopt;
  // What follows it does not count as ground, and stands on the ground with its foot.
  std::vector<Key> except = {*drawnPath};
  float height = 0;
  for (const Key key : session.Document()->LinkedTo({*drawnPath})) {
    const Stage::Thing* const thing = stage.Find(key);
    if (!thing || PathOf(*session.Document(), key) != drawnPath)
      continue;
    except.push_back(key);
    if (!thing->IsMarker())
      height = thing->place[1] - thing->low[1];
  }
  const Vector& last = points.back();
  if (!ImGui::GetIO().KeyShift)
    if (const auto surface = SurfaceAt(session, MouseNow(), except))
      return Vector{Snap((*surface)[0], grid), (*surface)[1] + height, Snap((*surface)[2], grid)};
  // At the height of the last point
  const Ray ray = m_lens.Through(MouseNow());
  constexpr float kMost = 300;
  const float way = std::fabs(ray.along[1]) > 1e-4f ? (last[1] - ray.from[1]) / ray.along[1] : -1;
  if (way <= 0 || way > kMost)
    return std::nullopt;
  const Vector place = ray.At(way);
  return Vector{Snap(place[0], grid), last[1], Snap(place[2], grid)};
}

void View::DrawPath(Session& session, bool isHovered) {
  const ImGuiIO& io = ImGui::GetIO();
  const Spot mouse = MouseNow();
  m_hovered = {};
  m_part = Handles::Part::None;
  if (!session.Document()->Find(*drawnPath)) { // it has been deleted, or its making undone
    drawnPath.reset();
    m_doing = Doing::Nothing;
    return;
  }
  if (isHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    m_from = mouse;
    m_doing = Doing::Pressed;
  }
  if (m_doing == Doing::Pressed && io.MouseDown[0] && std::hypot(mouse[0] - m_from[0], mouse[1] - m_from[1]) > 4 * m_scale)
    m_doing = Doing::Looking;
  if (io.MouseDown[0])
    return;
  if (std::exchange(m_doing, Doing::Nothing) != Doing::Pressed)
    return;
  if (const auto place = NextPoint(session)) {
    LevelDocument& document = *session.Document();
    const std::size_t count = PointsOf(*document.Find(*drawnPath)).size();
    InsertPoint(document, *drawnPath, count, *place, ++m_gesture);
  }
}

void View::DrawNextPoint(Session& session, ImDrawList& list) const {
  const NodePtr node = drawnPath ? session.Document()->Find(*drawnPath) : nullptr;
  if (!node || m_doing == Doing::Looking || !ImGui::IsWindowHovered())
    return;
  const auto points = PointsOf(*node);
  const auto next = NextPoint(session);
  if (!next || points.empty())
    return;
  constexpr ImU32 kColor = IM_COL32(255, 225, 90, 255);
  DrawLine(list, points.back(), *next, kColor, 2);
  if (const auto spot = m_lens.Project(*next))
    list.AddCircleFilled({(*spot)[0], (*spot)[1]}, 5 * m_scale, kColor);
  char text[96];
  std::snprintf(text, sizeof text, "Point %zu, %.1f m   Shift: same height   Esc: done", points.size() + 1, static_cast<double>(Length(*next - points.back())));
  const Spot mouse = MouseNow();
  DrawCaption(list, {mouse[0] + 16 * m_scale, mouse[1] + 12 * m_scale}, text);
}

void View::ShowMovement(Session& session) {
  Stage& stage = *session.Scene();
  if (!showsMovement) {
    m_movesSince = 0;
    return stage.SetShifts({});
  }
  if (m_movesSince == 0)
    m_movesSince = ImGui::GetTime();
  const auto seconds = static_cast<float>(ImGui::GetTime() - m_movesSince);
  std::map<Key, Vector> shifts;
  for (const auto& [key, thing] : stage.Things()) {
    if (thing.IsMarker() && thing.kind == Kind::Path)
      continue;
    const auto path = PathOf(*session.Document(), key);
    const Stage::Thing* const way = path ? stage.Find(*path) : nullptr;
    if (!way || !way->curve || way->curve->Length() <= 0)
      continue;
    const LevelPath& curve = *way->curve;
    const float start = curve.IsAbsolute() ? curve.ArriveTime(curve.ClosestPoint(thing.place)) : 0;
    // One that ends begins again after a moment.
    const float time = curve.Kind() == LevelPath::Type::Once ? std::min(start + std::fmod(seconds, curve.Length() + 1), curve.Length() * 0.9999f) : curve.Wrap(start + seconds);
    shifts[key] = curve.Position(time) - (curve.IsAbsolute() ? thing.place : curve.Position(0));
  }
  stage.SetShifts(std::move(shifts));
}

} // namespace vexxed::editor

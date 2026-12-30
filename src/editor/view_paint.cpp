// Painting the ground of a world, and how far Vexx can jump there.
#include "view.hpp"

#include "world_objects.hpp"

#include "collision/solid_world.hpp" // Invert

#include <aurora/imgui.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace vexxed::editor {

using namespace vector_math;

std::vector<std::size_t> View::FindBrushed(Session& session, const Spot& mouse) const {
  const World* const world = session.OpenWorld();
  const Session::Ground& ground = session.OpenGround();
  const auto back = Invert(world->Place());
  if (!back || !ground.map)
    return {};
  const Ray ray = m_lens.Through(mouse), inside{Transform(*back, ray.from), Rotate(*back, ray.along)};
  const auto& faces = ground.Solid().faces;
  std::optional<std::size_t> best;
  float nearest = 1e30f;
  for (std::size_t i = 0; i < faces.size(); ++i) {
    const auto& [a, b, c] = faces[i].corners;
    const auto distance = HitTriangle(inside, a, b, c);
    if (distance && *distance < nearest && (world->bothSides || Dot(inside.along, Cross(b - a, c - a)) < 0)) {
      nearest = *distance;
      best = i;
    }
  }
  if (!best)
    return {};
  if (brush->reach == Reach::Material) {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < faces.size(); ++i)
      if (faces[i].material == faces[*best].material)
        out.push_back(i);
    return out;
  }
  constexpr float kFlat = 12; // degrees from one triangle to the next
  return ground.neighbors->FlatAround(*best, brush->reach == Reach::Flat ? kFlat : 0);
}

void View::Paint(Session& session, bool isHovered) {
  const ImGuiIO& io = ImGui::GetIO();
  m_hovered = {};
  m_part = Handles::Part::None;
  if (m_doing != Doing::Looking)
    m_brushed = isHovered || m_doing == Doing::Dragging ? FindBrushed(session, MouseNow()) : std::vector<std::size_t>{};
  if (isHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    m_doing = m_brushed.empty() ? Doing::Looking : Doing::Dragging;
    ++m_gesture;
  }
  if (!io.MouseDown[0]) {
    m_doing = Doing::Nothing;
    return;
  }
  if (m_doing != Doing::Dragging)
    return;
  const Session::Ground& ground = session.OpenGround();
  const Surface surface = io.KeyShift ? Surface::Plain : brush->surface;
  World changed = *session.OpenWorld();
  bool isNew = false;
  for (const std::size_t face : m_brushed) {
    if (ground.surfaces[face] == surface)
      continue;
    isNew = true;
    EraseMark(changed.paint, ground.marks[face]);
    if (surface != Surface::Plain)
      changed.paint[ground.marks[face]] = surface;
  }
  if (isNew)
    session.ChangeWorld(changed, "Paint", m_gesture);
}

void View::DrawBrush(Session& session, ImDrawList& list) const {
  if (m_brushed.empty() || m_doing == Doing::Looking)
    return;
  constexpr std::size_t kMost = 1500; // triangles, so that a large material does not take too long
  const bool erases = ImGui::GetIO().KeyShift;
  const auto& info = InfoOf(erases ? Surface::Plain : brush->surface);
  const ImU32 color = IM_COL32(info.color[0], info.color[1], info.color[2], 230);
  const Matrix place = session.OpenWorld()->Place();
  const auto& faces = session.OpenGround().Solid().faces;
  for (std::size_t i = 0; i < std::min(m_brushed.size(), kMost); ++i) {
    if (m_brushed[i] >= faces.size())
      return;
    const auto& corners = faces[m_brushed[i]].corners;
    for (std::size_t edge = 0; edge < 3; ++edge)
      DrawLine(list, Transform(place, corners[edge]), Transform(place, corners[(edge + 1) % 3]), color, 1.5f);
  }
  const Spot mouse = MouseNow();
  const std::size_t count = m_brushed.size();
  DrawCaption(list, {mouse[0] + 16 * m_scale, mouse[1] + 12 * m_scale},
              std::string(erases ? "Erase" : info.name) + ": " + std::to_string(count) + (count == 1 ? " triangle" : " triangles"));
}

void View::DrawGuide(Session& session, ImDrawList& list) const {
  // From VexxSettings: the way up is the square of the speed by twice the gravity of 27.9
  struct Jump {
    float size;
    const char* name;
    ImU32 color;
  };
  constexpr Jump kHeights[] = {{kVexxHeight, "Vexx", IM_COL32(255, 255, 255, 255)}, {2.2f, "jump", IM_COL32(120, 225, 110, 255)},
                               {3.0f, "double jump", IM_COL32(255, 214, 92, 255)}, {3.3f, "ledge with a jump", IM_COL32(255, 220, 60, 255)}, {4.3f, "high jump", IM_COL32(255, 150, 60, 255)}};
  constexpr Jump kWays[] = {{4.7f, "running jump 4.7 m", IM_COL32(120, 225, 110, 255)}, {7.8f, "long jump 7.8 m", IM_COL32(255, 150, 60, 255)}};
  const auto ground = SurfaceAt(session, MouseNow(), {});
  if (!ground)
    return;
  float below = 0;
  for (const Jump& jump : kHeights) {
    const Vector from = *ground + Vector{0, below, 0}, to = *ground + Vector{0, jump.size, 0};
    DrawLine(list, from, to, jump.color, 4);
    const Vector right = Vector{m_lens.view[0][0], m_lens.view[0][1], m_lens.view[0][2]} * 0.35f;
    DrawLine(list, to - right, to + right, jump.color, 2);
    if (const auto spot = m_lens.Project(to + right))
      list.AddText({(*spot)[0] + 5 * m_scale, (*spot)[1] - 7 * m_scale}, jump.color, (std::string(jump.name) + " " + std::to_string(jump.size).substr(0, 3) + " m").c_str());
    below = jump.size;
  }
  constexpr int kSteps = 48;
  for (const Jump& jump : kWays) {
    const auto at = [&](int i) {
      const float turn = static_cast<float>(i) * 2 * std::numbers::pi_v<float> / kSteps;
      return *ground + Vector{std::cos(turn) * jump.size, 0.05f, std::sin(turn) * jump.size};
    };
    for (int i = 0; i < kSteps; ++i)
      DrawLine(list, at(i), at(i + 1), jump.color, 1.5f);
    // Its name on the side of the camera
    const Vector side = Direction(Vector{m_camera.eye[0] - (*ground)[0], 0, m_camera.eye[2] - (*ground)[2]}, {0, 0, 1});
    if (const auto spot = m_lens.Project(*ground + side * jump.size))
      list.AddText({(*spot)[0] + 5 * m_scale, (*spot)[1]}, jump.color, jump.name);
  }
}

} // namespace vexxed::editor

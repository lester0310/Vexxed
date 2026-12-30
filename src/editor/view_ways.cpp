// Where Vexx has been in the last test, and the places that he could not leave again, on top of the level.
#include "view.hpp"

#include <aurora/imgui.h>

#include <algorithm>
#include <cmath>

namespace vexxed::editor {

using namespace vector_math;

void View::LookAt(const Vector& place, float away) {
  m_camera.tilt = -50;
  const Matrix view = m_camera.View();
  m_camera.eye = place + Vector{view[2][0], view[2][1], view[2][2]} * away;
}

void View::DrawWalked(Session& session, ImDrawList& list) const {
  constexpr float kFar = 250, kAbove = 0.15f, kCross = 0.45f;
  const auto& steps = session.Walked();
  for (std::size_t i = 0; i < steps.size(); ++i) {
    const WalkedStep& step = steps[i];
    const Vector place = step.place + Vector{0, kAbove, 0};
    if (Length(place - m_camera.eye) > kFar)
      continue;
    const bool isAir = step.kind == WalkedStep::Kind::Air;
    if (!step.isFirst && i > 0)
      DrawLine(list, steps[i - 1].place + Vector{0, kAbove, 0}, place, isAir ? IM_COL32(255, 214, 92, 230) : IM_COL32(96, 220, 150, 230), 2);
    if (step.kind != WalkedStep::Kind::Death)
      continue;
    for (const float side : {-1.0f, 1.0f})
      DrawLine(list, place + Vector{-kCross * side, 0, -kCross}, place + Vector{kCross * side, 0, kCross}, IM_COL32(255, 84, 84, 255), 4);
    if (const auto spot = m_lens.Project(place + Vector{0, kCross, 0}))
      DrawCaption(list, *spot, "died here");
  }
}

void View::DrawTraps(ImDrawList& list) const {
  constexpr std::size_t kMost = 6000; // squares
  constexpr float kAbove = 0.06f, kFar = 300;
  const float half = trapWidth / 2;
  for (std::size_t i = 0; i < std::min(traps.size(), kMost); ++i) {
    const Vector middle = traps[i] + Vector{0, kAbove, 0};
    if (Length(middle - m_camera.eye) > kFar)
      continue;
    ImVec2 spots[4];
    bool isSeen = true;
    for (int corner = 0; corner < 4 && isSeen; ++corner) {
      const auto spot = m_lens.Project(middle + Vector{corner == 0 || corner == 3 ? -half : half, 0, corner < 2 ? -half : half});
      isSeen = spot.has_value();
      if (spot)
        spots[corner] = {(*spot)[0], (*spot)[1]};
    }
    if (isSeen)
      list.AddQuadFilled(spots[0], spots[1], spots[2], spots[3], IM_COL32(255, 70, 70, 105));
  }
}

} // namespace vexxed::editor

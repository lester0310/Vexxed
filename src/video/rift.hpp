// The view through a rift into another level (see src/game/portals.hpp), before the level with the rift is drawn:
//
//   if (rift.Begin(...)) {
//     // draw the other level with the camera of Begin
//     rift.End(...);
//   }
//
// The other level is only drawn where the opening is on the screen. Then the depth of the picture is as if a wall were in the opening,
// and nothing else: what comes later hides it only in front of the opening and beside it.
#pragma once

#include "files/matrix.hpp"
#include "files/model_cut.hpp"
#include "files/vector.hpp"
#include "video/model.hpp"

#include <dolphin/mtx.h>

#include <array>
#include <cstddef>
#include <utility>
#include <vector>

namespace vexxed {

// The surface of the rift through which Vexx has come, in the level where he is now
struct RiftSurface {
  Vector middle, front; // `front`: the direction in which he came out, with the length 1
};
// He is through, but the camera is still behind the rift. What is behind it must not hide him then: from now on, DrawModels leaves it out
// (see LimitDrawing). Returns false, and does nothing, if the camera is in front.
bool LimitToFront(const RiftSurface& surface, const Matrix& camera);

// The models that reach through the rift, without what is behind it. Only of those that stand alone in one place, such as the walls.
class RiftCut {
public:
  RiftCut() = default;
  RiftCut(const std::vector<PlacedModel>& models, const RiftSurface& surface);
  void Swap(std::vector<PlacedModel>& models); // before and after drawing them

private:
  std::vector<std::pair<std::size_t, ModelCut>> m_cuts;
};

// Keeps the picture in the opening, whose corners are as the camera sees them: from now on, its depth is as if a wall were there, and
// everything else is as far away as possible. The camera must be set up again after it.
void KeepOpening(std::array<Vector, 4> corners, float farthest, float fieldOfView);

class RiftView {
public:
  // `corners`: of the opening in this level, one after the other around it. `through`: from this level to the other one.
  // `camera`: from this level to the camera. `view` gets the way from the other level to the camera, which is set up.
  // Returns false if nothing of it can be seen.
  bool Begin(const std::array<Vector, 4>& corners, const Matrix& through, const Matrix& camera, float farthest, float fieldOfView, Mtx view);
  // `farthest`: what the camera of this level sees. It must be set up again after it.
  void End(float farthest);

private:
  std::array<Vector, 4> m_corners{}; // as the camera sees them
  float m_fieldOfView = 0;
};

} // namespace vexxed

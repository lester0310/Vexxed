// The rifts that lead from one level to another: objects whose code is "Portal", such as those behind the doors of the hub. Vexx goes
// through one when his middle passes its surface from the front.
//
//   PO_L  the level behind it          PO_N  the name of the object there at which he comes out
//   PO_T  it opens when he is this near; less than 0: always, while it is on
//   PO_F  1: he can only look into it. Links bring him away there, as behind the doors of the first level
//
// In the original, both levels are there at the same time: the rift shows the other side, and he goes through without a break.
// Here the other level is loaded when the rift opens, and stands still until he is there. See src/video/rift.hpp, Portal.cpp of Vexx
// Decompiled, and docs/notes/hub.md.
#pragma once

#include "collision/solid_world.hpp"
#include "files/level.hpp"
#include "files/model.hpp"
#include "game/level_effects.hpp"
#include "game/level_links.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class Portals {
public:
  struct Way {
    std::string level, entrance;
  };

  explicit Portals(const LinkedLevel& level);
  // Without this, each opening is a rectangle. `read`: the model with this file name, or nothing
  void TakeShapes(const LinkedLevel& level, const std::function<std::optional<Model>(const std::string&)>& read);

  // Once a frame, with where Vexx is. Returns where he goes if he has gone through one that is on and can be seen.
  std::optional<Way> Update(const LevelLinks& links, const Vector& position);

  // The rift that is open and near enough to see through it, or nothing. The nearest one if there are several
  struct Opening {
    std::size_t object;
    Way way;
    std::vector<Vector> corners; // of its surface, one after the other around it; at least 3
    Vector front;                // the direction to the side from which one looks into it
    Matrix place;                  // from it to the level
  };
  std::optional<Opening> FindOpening(const LevelLinks& links, const Vector& position) const;
  // From this level to the other one, where the object `name` is the other side of the opening
  static std::optional<Matrix> Through(const Opening& opening, const LinkedLevel& other);

  // Where he comes out of the object with this name: in front of it, on the ground. Nothing if it is no portal.
  static std::optional<Level::Start> FindExit(const LinkedLevel& level, const std::string& name, const SolidWorld& solids);

private:
  struct Portal {
    std::size_t object;
    Way way;
    Matrix toPortal; // from the level to it: x to the side, y up, z to the front
    Vector middle, half; // of its surface
    std::vector<Vector> corners;
    std::size_t axis = 2; // its own one that leads to the front; 1: it lies flat, like a well
    float distance;      // PO_T: from here on it is open
    bool letsPass;       // PO_F
  };

  std::vector<Portal> m_portals;
  std::optional<Vector> m_before; // where he was in the last frame
};

} // namespace vexxed

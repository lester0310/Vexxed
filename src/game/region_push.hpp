// What the regions of a level do to somebody who is in them: wind, updrafts, and currents that follow a path.
//
// CRegion::ApplyTo in Region.cpp of Vexx Decompiled. Its changes of the gravity are left out, because no level uses them, and so is the
// strength of a region, which no link changes. Drag belongs to the water, see collision/water.hpp.
#pragma once

#include "files/matrix.hpp"
#include "files/paths.hpp"
#include "files/vector.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace vexxed {

struct RegionSettings {
  // What a field does with its result: a push, one that also depends on the drag, a movement, or his whole speed
  enum class Effect { None, Force, DragForce, Movement, Speed };
  struct Field {
    Effect effect = Effect::None;
    bool isRelative = false; // to the axes of the region, not of the level
    std::array<float, 3> strength{}, ramp{}; // `ramp`: how much stronger it is for each metre of distance
  };
  struct Point {
    Effect effect = Effect::None;
    float strength = 0, ramp = 0;
  };
  struct Along : Point {
    float inward = 0, inwardRamp = 0; // towards the path
    bool isFlat = false;              // it does not lift him to the path
  };
  float density = 0, drag = 0; // those with a density are water
  bool isOn = false;
  std::uint32_t types = 0; // what it is made of, for the sounds on a pole: CollisionMesh::Material::types
  std::uint32_t appliesTo = 1; // the kinds of objects, 1 are all
  std::uint32_t triggerTypes = 0; // r_tt: kinds of objects whose enter/exit triggers this region
  // Straight ahead, and for each axis: towards it, towards the plane across it, or around it. Less than 0 is the other way.
  Field linear{}, axial{}, planar{}, circular{};
  Point point{}; // towards its middle
  Along path{};

  bool Pushes() const {
    return linear.effect != Effect::None || axial.effect != Effect::None || planar.effect != Effect::None || circular.effect != Effect::None ||
           point.effect != Effect::None || path.effect != Effect::None;
  }
};

struct RegionPush {
  std::optional<Vector> speed; // he has this one now
  Vector force{};              // newtons
  Vector dragForce{};          // times the area that he shows to the water
  Vector movement{};           // metres a second, without changing his speed
  float drag = 0;              // of the regions that are no water: it slows him, see Vexx::FollowPush. IsNothing does not count it

  bool IsNothing() const { return !speed && force == Vector{} && dragForce == Vector{} && movement == Vector{}; }
};

// `path` takes 1 in all, see LevelPath::WithLengthOne, or is null.
void AddPush(RegionPush& push, const RegionSettings& region, const Matrix& place, const LevelPath* path, const Vector& position);

} // namespace vexxed

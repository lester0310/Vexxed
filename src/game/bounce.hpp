// Things that push those who touch them: pillows and drums throw Vexx up, conveyor belts carry him along. Without graphics.
// The rules follow CBounceBehaviour in BounceBehaviour.cpp of Vexx Decompiled.
#pragma once

#include "files/compiled_text.hpp"
#include "files/vector.hpp"

#include <array>
#include <cstdint>

namespace vexxed {

struct BounceSettings {
  enum class Kind { None, Carries, Throws, ThrowsByMass };
  enum class Axes { Level, Object, Surface, Away, AwayFlat }; // Away: the last axis points from the object to him
  struct Push {
    Kind kind = Kind::None;
    Axes axes = Axes::Level;
    Vector keeps{}; // this part of his speed stays, below 0 the other way
    Vector adds{};  // to his speed; for Carries, the speed itself
    Vector most{};  // 0: no limit
    float mostSpeed = 0;
  };
  static constexpr std::uint32_t kThrown = 1, kKnockedBack = 2;

  std::array<Push, 2> pushes{};
  std::uint32_t targets = 8; // the kinds of objects that it pushes, bits of LinkedLevel::Type::kinds
  std::uint32_t nudge = 0;   // what else happens to him
  float lockTime = 0;        // so long he cannot steer in the air
  float pause = 0;           // seconds until it pushes again

  void Apply(const TextPart& settings); // actor_variables, first of the type and then of the object
  bool PushesVexx() const { return (targets & 8) != 0 && (nudge != 0 || pushes[0].kind != Kind::None || pushes[1].kind != Kind::None); }
};

// The speed that he has after this push
Vector Throw(const BounceSettings::Push& push, const Vector& speed, const std::array<Vector, 3>& axes, float mass);

} // namespace vexxed

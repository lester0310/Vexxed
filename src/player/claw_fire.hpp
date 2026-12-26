// The fire of Vexx's claws: with full power he can light them, and then throws balls of fire, until the power is used up. It follows
// CVexxFireBallMode and CTracker of Vexx Decompiled. It draws nothing. See docs/notes/attacks.md.
#pragma once

#include "collision/solid_world.hpp"
#include "files/vector.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace vexxed {

class ClawFire {
public:
  static constexpr std::size_t kNone = static_cast<std::size_t>(-1);
  static constexpr int kCost = 25; // of the power, for each ball
  static constexpr float kDamage = 3, kRadius = 0.3f;

  void Light(); // the claws burn from now on
  // What is left of the power after this time, while they burn
  int Burn(int power, float seconds);

  struct Target {
    std::size_t creature = kNone; // any number of the caller
    Vector position{}, middle{};  // of its body
    float radius = 0.5f;
  };
  // A new ball, or nothing if the power is too low or the last ball was just now. `yaw`: where Vexx looks. The caller takes kCost off.
  bool Throw(int power, const Vector& position, float yaw, std::span<const Target> targets);

  struct Ball {
    std::size_t object = kNone; // for the caller, who sets it after Throw
    Vector position{}, velocity{};
    std::size_t target = kNone;
    float age = 0;
  };
  std::vector<Ball>& Balls() { return m_balls; }

  struct Event {
    Ball ball; // it is gone
    std::size_t creature = kNone; // that it has hit; without one: a wall
    bool isOver = false; // it has hit nothing for too long
  };
  // `targets`: all that can be hit now
  const std::vector<Event>& Update(float seconds, const SolidWorld& world, std::span<const Target> targets);
  void Clear() { m_balls.clear(); }
  // Where his arm points for a moment after he has thrown one; nothing if that is not in front of him
  std::optional<Vector> Aim(const Vector& position, float yaw) const;

private:
  std::size_t FindTarget(const Vector& position, float yaw, std::span<const Target> targets);
  std::optional<Event> Step(Ball& ball, const SolidWorld& world, std::span<const Target> targets) const;

  std::vector<Ball> m_balls;
  std::vector<Event> m_events;
  std::vector<std::size_t> m_lastTargets; // he prefers others
  Vector m_aim{};
  float m_aimTime = 0; // how long he still points there
  float m_used = 0;    // a part of one point
  float m_pause = 0;   // until the next ball
  float m_waiting = 0; // time that is less than a step
};

} // namespace vexxed

// The blows of Vexx that go on for a moment after they have begun, each at the place where it began. Who comes into one is hit by it,
// too. It follows CRecentPlayerAttacks in PlayerAttack.cpp of Vexx Decompiled.
#pragma once

#include "creatures/creature.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace vexxed {

class LastingBlows {
public:
  // `feelsWalls`: this one also looked for walls
  void Add(const Blow& blow, float seconds, bool feelsWalls) {
    if (seconds > 0)
      m_all.push_back({blow, seconds, feelsWalls});
  }
  void Clear() { // his mode changes
    m_all.clear();
    m_recent.clear();
  }

  // CRecentPlayerAttacks::Add and FindAttack: every blow of his mode is remembered with its place and with where it is from him. While
  // the way from that place to where it would be now leads through a creature, the touch of the creature does nothing to him. A blow
  // with a time is forgotten after it, one without when his mode changes.
  void Remember(const Blow& blow, float seconds, const Vector& vexx, float yaw) {
    m_recent.push_back({blow.to, Turned({blow.to[0] - vexx[0], blow.to[1] - vexx[1], blow.to[2] - vexx[2]}, -yaw), blow.radius, seconds});
  }
  std::vector<Prey::Cover> Covers(const Vector& vexx, float yaw) const {
    std::vector<Prey::Cover> out;
    for (const Recent& one : m_recent) {
      const Vector now = Turned(one.fromVexx, yaw);
      out.push_back({one.place, {vexx[0] + now[0], vexx[1] + now[1], vexx[2] + now[2]}, one.radius});
    }
    return out;
  }

  // Strikes again with each one that is not over.
  template <typename Strike> void Update(float passed, const Strike& strike) {
    for (One& one : m_all)
      one.left -= passed;
    std::erase_if(m_all, [](const One& one) { return one.left <= 0; });
    std::erase_if(m_recent, [&](Recent& one) { return one.left > 0 && (one.left -= passed) <= 0; });
    for (const One& one : m_all)
      strike(one.blow);
  }

  // The place of the last one that looked for walls: the next one looks from there on.
  std::optional<Vector> LastWallCheck() const {
    const auto found = std::find_if(m_all.rbegin(), m_all.rend(), [](const One& one) { return one.feelsWalls; });
    return found == m_all.rend() ? std::nullopt : std::optional(found->blow.to);
  }

private:
  struct One {
    Blow blow;
    float left;
    bool feelsWalls;
  };
  std::vector<One> m_all;
  struct Recent {
    Vector place, fromVexx; // where it began, and where it is from him, as if he looked along z
    float radius;
    float left; // seconds; 0: until his mode changes
  };
  std::vector<Recent> m_recent;
  static Vector Turned(const Vector& way, float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    return {way[0] * c + way[2] * s, way[1], -way[0] * s + way[2] * c};
  }
};

} // namespace vexxed

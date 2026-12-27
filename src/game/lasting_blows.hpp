// The blows of Vexx that go on for a moment after they have begun, each at the place where it began. Who comes into one is hit by it,
// too. It follows CRecentPlayerAttacks in PlayerAttack.cpp of Vexx Decompiled.
#pragma once

#include "creatures/creature.hpp"

#include <algorithm>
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
  void Clear() { m_all.clear(); } // his mode changes

  // Strikes again with each one that is not over.
  template <typename Strike> void Update(float passed, const Strike& strike) {
    for (One& one : m_all)
      one.left -= passed;
    std::erase_if(m_all, [](const One& one) { return one.left <= 0; });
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
};

} // namespace vexxed

// Invisible targets for the blows of Vexx: objects with the plain code "Creature", which have health and a ball around them, but no model.
// The two in Timberdale (DummyEnemy.atr) are the eyes of a stone head: when one is struck, its light goes on.
//
// In the original they are creatures that never move (CSimpleCreature). Here, they only feel blows, once. See CCreature::HandleDamage of Vexx
// Decompiled, and docs/notes/links.md.
#pragma once

#include "files/vector.hpp"
#include "game/level_effects.hpp"
#include "game/level_links.hpp"

#include <cstddef>
#include <vector>

namespace vexxed {

class BlowTargets {
public:
  explicit BlowTargets(const LinkedLevel& level);

  struct Hit {
    std::size_t object;
    float health; // that is left
  };
  // A ball goes from one point to another. Each attack has a number, and is felt only once. One without health feels nothing more.
  std::vector<Hit> Strike(const LevelLinks& links, const Vector& from, const Vector& to, float radius, int number, float damage);

private:
  struct Target {
    std::size_t object;
    const std::vector<LinkedLevel::Ball>* balls;
    float health;
    int struck = 0; // the number of the last attack
  };
  std::vector<Target> m_targets;
};

} // namespace vexxed

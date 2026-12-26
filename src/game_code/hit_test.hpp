// The hit test of the original game, for one mesh. It is the code of Vexx Decompiled itself, not a rewrite.
//
// Only in builds with VEXXED_GAME_CODE, to compare: FindHit in collision/solid_world.hpp must give the same results.
#pragma once

#include "collision/solid_world.hpp"

#include <array>
#include <memory>
#include <optional>

namespace vexxed {

class GameHitTest {
public:
  explicit GameHitTest(const CollisionMesh& mesh);
  GameHitTest(GameHitTest&&) noexcept;
  ~GameHitTest();

  // `mesh` must be the one that this object was made from, or a copy of it.
  std::optional<Hit> FindHit(const CollisionMesh& mesh, const std::array<float, 3>& start,
                             const std::array<float, 3>& movement, float radius) const;

private:
  struct Tree;
  std::unique_ptr<Tree> m_tree;
};

} // namespace vexxed

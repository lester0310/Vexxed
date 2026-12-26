// Fixed models without what is behind a plane, for the view through a rift: there, the camera is behind walls that must not be seen.
#pragma once

#include "files/matrix.hpp"
#include "files/model.hpp"
#include "files/vector.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace vexxed {

// The pieces of one model that the plane goes through, without their triangles behind it
class ModelCut {
public:
  // `place`: from the model to the level, where the plane goes through `middle`. `front`: the side that stays; its length is 1
  ModelCut(const Model& model, const Matrix& place, const Vector& middle, const Vector& front);

  bool IsEmpty() const { return m_pieces.empty(); }
  // Puts these pieces into the model, or after that the whole ones again.
  void Swap(Model& model);

private:
  struct Piece {
    std::size_t number;
    std::vector<std::uint8_t> commands;
  };
  std::vector<Piece> m_pieces;
};

} // namespace vexxed

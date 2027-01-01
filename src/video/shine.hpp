// Light of things that shine on the level around them, such as a ball of fire in the air. All that is near is drawn once more, and added
// to the picture. So the edge of the light is round, also on large triangles. See docs/notes/lights.md.
#pragma once

#include "files/film.hpp"
#include "files/materials.hpp"
#include "files/matrix.hpp"
#include "files/vector.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace vexxed {

struct Shine {
  Vector position{}; // in the level
  float reach = 0;
  std::array<std::uint8_t, 3> color{};
};

// For all that DrawModels draws, until the next call
void SetShines(std::vector<Shine> shines);

// The rest is for DrawModels.
const std::vector<Shine>& Shines();

// Which part of a model one of them reaches
struct ShineBall {
  Vector middle{}; // in the space of the model
  float reach = 0;
  bool Touches(const Vector& low, const Vector& high) const;
};
std::optional<ShineBall> FindShineBall(const Shine& shine, const Matrix& place);

// Prepares the chip for a material in this light. `place`: from the model to the level
void UseShine(const Shine& shine, const MaterialSet::Material& material, const std::vector<Film>& textures, const Matrix& place, float seconds);

} // namespace vexxed

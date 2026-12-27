// Draws a model with a skeleton.
#pragma once

#include "files/character.hpp"
#include "files/film.hpp"
#include "files/matrix.hpp"

#include <span>
#include <vector>

namespace vexxed {

// Draws the character in the middle of the screen, turned around its vertical axis. `vertices` are those of
// the character, at rest or moved by an animation. The rules for `textures` are those of DrawModel, and they
// also count for `vertices`.
void DrawCharacter(const Character& character, const std::vector<Character::Vertex>& vertices,
                   const std::vector<Film>& textures, float degrees, float seconds);

// The same drawing with the viewport and projection already set by the caller.
void DrawCharacter(const Character& character, const std::vector<Character::Vertex>& vertices,
                   const std::vector<Film>& textures, const Matrix& matrix, float seconds);

// Draws only the solid parts, or only those that can be seen through, in several places. `views` lead from the
// character to the camera, which has been set up. With an `opacity` below 1, everything can be seen through. Before, call UseLights, and
// GXInvalidateVtxCache once in a frame.
void DrawCharacterParts(const Character& character, const std::vector<Character::Vertex>& vertices,
                        const std::vector<Film>& textures, std::span<const Matrix> views, bool transparent, float seconds,
                        float opacity = 1);

// Draws all of its parts with what the chip has been set up for, without their materials.
void DrawCharacterOutline(const Character& character, const std::vector<Character::Vertex>& vertices, const Matrix& view);

} // namespace vexxed

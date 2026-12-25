// Draws a model with a skeleton.
#pragma once

#include "files/character.hpp"
#include "files/film.hpp"
#include "files/matrix.hpp"

#include <vector>

namespace vexxed {

// Draws the character in the middle of the screen, turned around its vertical axis. `vertices` are those of
// the character, at rest or moved by an animation. The rules for `textures` are those of DrawModel, and they
// also count for `vertices`.
void DrawCharacter(const Character& character, const std::vector<Character::Vertex>& vertices,
                   const std::vector<Film>& textures, float degrees, float seconds);

// Draws only the solid parts, or only those that can be seen through. `view` leads from the character to the
// camera, which has been set up.
void DrawCharacterParts(const Character& character, const std::vector<Character::Vertex>& vertices,
                        const std::vector<Film>& textures, const Matrix& view, bool transparent, float seconds);

} // namespace vexxed

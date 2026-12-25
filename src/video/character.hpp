// Draws a model with a skeleton.
#pragma once

#include "files/character.hpp"
#include "files/texture.hpp"

#include <vector>

namespace vexxed {

// Draws the character in the middle of the screen, turned around its vertical axis. `vertices` are those of
// the character, at rest or moved by an animation. The rules for `textures` are those of DrawModel, and they
// also count for `vertices`.
void DrawCharacter(const Character& character, const std::vector<Character::Vertex>& vertices,
                   const std::vector<Texture>& textures, float degrees);

} // namespace vexxed

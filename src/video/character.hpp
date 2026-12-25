// Draws a model with a skeleton.
#pragma once

#include "files/character.hpp"
#include "files/texture.hpp"

#include <vector>

namespace vexxed {

// Draws the character at rest, in the middle of the screen, turned around its vertical axis. The rules for
// `textures` are those of DrawModel.
void DrawCharacter(const Character& character, const std::vector<Texture>& textures, float degrees);

} // namespace vexxed

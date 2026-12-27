#pragma once

#include "scene/scene.hpp"

#include "files/game_files.hpp"

#include <cstdint>
#include <vector>

namespace vexxed {

void AddCharacter(GameFiles& files, const Level::Object& object, const std::vector<std::uint8_t>& model, Character character,
                  std::vector<Matrix> places, TextureCache& cache, Scene& scene);
// Moves the characters of the level to where they are at this moment.
void MoveCharacters(Scene& scene, float seconds);

} // namespace vexxed

#pragma once

#include "scene/assets.hpp"
#include "scene/scene.hpp"

#include "files/game_files.hpp"

#include <cstdint>
#include <vector>

namespace vexxed {

void AddCharacter(GameFiles& files, const Level::Object& object, LoadedCharacter loaded, std::vector<Matrix> places,
                  Scene& scene);
// Moves the characters of the level to where they are at this moment.
void MoveCharacters(Scene& scene, float seconds);

} // namespace vexxed

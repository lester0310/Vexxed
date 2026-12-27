// The command "gltf" of vexxed-files: saves models, characters and levels for Blender.
#pragma once

#include "files/game_files.hpp"

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace vexxed {

// A model with a skeleton (.atf) is saved with each animation of the same bones that has one of `texts` in its name; of a fixed
// model (.mtf) or a level (.atr) there are none. `findAnimations`: the names of all animations. Returns what the program returns.
int SaveGltf(GameFiles& files, const std::string& wanted, const char* path, const std::vector<std::string>& texts,
             const std::function<std::set<std::string>()>& findAnimations);

} // namespace vexxed

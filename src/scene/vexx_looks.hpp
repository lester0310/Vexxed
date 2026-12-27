// How Vexx looks: as usual, of stone when a link wants it, or with the model of the movies when the player wants to compare them.
//
// The model of the movies has more triangles and larger pictures, but the same bones and the same targets for his face. So all of
// his animations and expressions fit it. The original shows it only in movies.
#pragma once

#include "scene/scene.hpp"

#include "files/game_files.hpp"

#include <string>

namespace vexxed {

// Reads all of them, so that the game does not stop for a moment later. After Vexx is in the level.
void LoadLooks(GameFiles& files, TextureCache& cache, Scene& scene);
// The event "Mesh": Vexx is made of stone, or as usual again.
void ChangeLook(Scene& scene, const std::string& model);
// Shows what the links and the player want now.
void UpdateLook(Scene& scene);

} // namespace vexxed

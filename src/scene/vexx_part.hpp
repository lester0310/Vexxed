#pragma once

#include "scene/scene.hpp"

#include "files/game_files.hpp"
#include "input/camera_input.hpp"
#include "menu/menus.hpp"

#include <string>

namespace vexxed {

bool LoadVexx(GameFiles& files, TextureCache& cache, Scene& scene, std::string& error);
void RunVexx(Scene& scene, CameraControls& controls, float passed);
void MoveWings(Scene& scene);
void LetClawsBurn(Scene& scene, bool burn);
void PressClaws(Scene& scene);
void UpdateClawFire(Scene& scene, float passed);
void MoveClawFlames(Scene& scene);
void MoveVexx(Scene& scene, const CameraControls& controls, float passed);
void UpdateLife(Scene& scene);
// What each button on a touchscreen would do now: that of Vexx himself, what stands before him, and the power of his claws.
TouchHints ButtonHints(const Scene& scene);
void KeepHeart(Scene& scene, Menus* menus);
void FindWay(Scene& scene);

} // namespace vexxed

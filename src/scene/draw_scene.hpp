#pragma once

#include "scene/scene.hpp"

#include <dolphin/mtx.h>

#include <cstddef>
#include <vector>

namespace vexxed {

Vector CameraPosition(const Mtx view);
Matrix ToMatrix(const Mtx view);
float LevelSize(const Scene& scene);
float FarthestView(const Scene& scene);
// The box around the ground. Some levels have an empty ground: then the box around all objects.
void FindLevelBox(Scene& scene);
void ShowSolids(Scene& scene, bool show);
// Vexx's own shadow, and the spots below others
void DrawShadows(Scene& scene, const LevelLights* lights, const Mtx view, float seconds); // `lights`: those of this frame
// Before the level itself, but after its shadows
void DrawBehind(Scene& scene, Mtx view, float seconds);
// The level from which he has come, around the picture of this one. It stands still.
void DrawLeft(Scene& scene, Mtx view, float seconds);
// Vexx and the creatures flash after a hit.
void ShowHits(Scene& scene, float passed);

} // namespace vexxed

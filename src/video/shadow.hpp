// Vexx's shadow on the level: a picture of him in one colour, as his light sees him.
#pragma once

#include "files/matrix.hpp"
#include "game/shadows.hpp"
#include "view_area.hpp"

#include <dolphin/mtx.h>

#include <optional>

namespace vexxed {

struct PlacedCharacter;

// Draws the picture. From then on, DrawModels lets the shadow fall on all models, until HideShadow. `camera`: from the
// level to the camera. Call it before anything else of the frame is drawn, and then set up the camera.
// The width and height of its picture: 240 in the original
void SetShadowLines(int lines);
void DrawShadow(const PlacedCharacter& character, const ShadowView& view, const Mtx camera);
void HideShadow();

// The rest is for DrawModels.

// What the light sees of a model at this place, or nothing if there is no shadow
std::optional<ViewArea> ShadowArea(const Matrix& place);
// For the model that is drawn next. `place`: from it to the level
void LoadShadowPlace(const Matrix& place);
// Tells the chip how to find the place in the picture, and which picture it is.
void UseShadowPicture(int texturePlace);

} // namespace vexxed

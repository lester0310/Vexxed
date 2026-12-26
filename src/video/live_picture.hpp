// A model that shows what another camera sees at this moment, such as the painting in the Hall of Heroes with Vexx in it.
//
//   Mtx view;
//   BeginLivePicture(camera, 4, 2, view);
//   // draw the level with this view
//   EndLivePicture(model.textures);
//   // then set up the usual camera again
//
// In the files it is an object with the code "Portal" and `snapshot`; its finger points to the place of the camera. `XFOV` and `YFOV`
// are what the camera sees, in degrees. See CPortal::Render of Vexx Decompiled.
#pragma once

#include "files/film.hpp"
#include "files/matrix.hpp"

#include <dolphin/mtx.h>

#include <vector>

namespace vexxed {

// What the model has instead of its own textures. The pictures must stay where they are in memory.
Film MakeLivePicture();
// `camera`: from the level to it
void BeginLivePicture(const Matrix& camera, float degreesWide, float degreesHigh, Mtx view);
void EndLivePicture(const std::vector<Film>& textures);

} // namespace vexxed

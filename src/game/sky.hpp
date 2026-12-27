// The time of day, and where the sky is: its colours, stars, sun, moon and clouds all move with the camera.
//
// Every level begins at noon, unless a link of its own says something else. Then a link of Vexx turns the clock to the saved hour. One day takes 90 minutes.
// The rules follow jinxed_level.cpp (start and speed of the clock), cskycolorsphere_setup.cpp, CSkyColorSphere::Update (colours),
// CSun::Update, CSun::UpdatePosition (sun) and cinitialpositionbackdrop_updateposition.cpp (clouds) of Vexx Decompiled.
// See docs/notes/sky.md.
#pragma once

#include "files/level.hpp"
#include "files/links.hpp"
#include "files/matrix.hpp"
#include "game/level_effects.hpp"

#include <array>
#include <functional>

namespace vexxed {

class DayClock {
public:
  void Advance(float seconds); // of the player's time
  // 0 is midnight, 0.5 noon; always below 1
  float Fraction() const { return static_cast<float>(m_fraction); }
  void SetFraction(double fraction); // only the part after the point counts

private:
  double m_fraction = 0.5;
};

// Sets the time that the links with the cause Setup give to the level. `holds`: whether the conditions of a link are true.
void SetStartTime(const LinkedLevel& level, const std::function<bool(const Link&)>& holds, DayClock& clock);

// How strongly the stars show: 1 at night, 0 by day.
float StarStrength(float dayFraction);
// How far the picture with the colours of the day is moved. One round of it is one day.
float SkyColorOffset(float dayFraction);

// Where a part of the sky is. `camera`: the position of the camera. `seconds`: since the start of the level.
Matrix PlaceBackdrop(const Level::Backdrop& backdrop, const std::array<float, 3>& camera, float dayFraction, float seconds);

} // namespace vexxed

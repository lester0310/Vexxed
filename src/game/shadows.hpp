// Shadows: from where the light comes that throws Vexx's shadow, and the dark spots below other characters and objects.
//
// Vexx's shadow has his shape. It is drawn as his light would see him, and falls on the level from there. A spot is a flat
// model on the ground, for objects with these settings:
//   A_SHL, A_SHW  length and width    A_SHH  how far below the object the ground may be
//   A_SHS  its size at that distance: 1 is as large as directly below the object
// The rules follow camera_behavior_follow.cpp and actor_hierarchy_behavior_suite.cpp of Vexx Decompiled. See
// docs/notes/shadows.md.
#pragma once

#include "files/compiled_text.hpp"
#include "files/matrix.hpp"
#include "files/vector.hpp"

namespace vexxed {

// How Vexx is seen from his light
struct ShadowView {
  Matrix toLight;    // from the level to the light, which looks towards smaller z
  float stretch = 1; // of the picture, in both directions
  Vector lamp{};     // near him, towards the light: the shadow fades with the distance from here
  Vector direction{}; // from the light to him

  // From the level to the picture: the first two numbers must be divided by the third.
  Matrix ToPicture() const;
};

// `target`: his middle. `size`: his largest one. `isFixed`: the light is exactly there, which is for climbing. All others
// are moved until they are nearly above him.
ShadowView AimShadow(Vector light, const Vector& target, float size, bool isFixed = false);

struct SpotShadow {
  float length = 0, width = 0, height = 0, strength = 0;

  // Distances from the camera in meters
  static constexpr float kFades = 13, kFarthest = 15;
  static float Opacity(float distance);

  void Apply(const TextPart& settings);
  bool IsEmpty() const { return length == 0; }
  // `fraction`: how much of `height` is between the object and the ground. `scale`: that of the object
  Matrix Place(const Vector& ground, const Vector& normal, float fraction, const Vector& scale) const;
};

} // namespace vexxed

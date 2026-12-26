// The camera of scripted scenes: objects of the kind "CameraAttractor" pull it, or the point where it looks, to themselves
// while the links have turned them on. The event "Camera" lets it lean and changes how much it shows.
//
// Settings of an attractor, of its type and then its own:
//   MAXSTRENGTH  1 pulls it all the way             AFFECTSTARGET  it pulls the point where the camera looks
//   TIMETOREACHMAXSTRENGTH  seconds; 0 is a cut      TIMETOTURNOFF  the same at the end; below 0 is a cut
//   CINEMATICPRIORITY  it is stronger than those without it
// An object of the kind "CameraCircle" pulls the camera to a circle around itself, on the side where Vexx is:
//   SCALE  the width of the circle                    PLAYERCAMERAVERTOFFSET  how far the camera is above him
//   PLAYERCAMERAHORZOFFSET  by how many degrees it may be beside him
// An object of the kind "CameraPath" is an attractor that moves along its path. A "LineMonitor" tells it how far, see sensors.hpp.
//   PREVENTUSERCAMERACONTROL 0  the player can still turn the camera
//   BEHAVIOR  0; the others (it moves by itself, or follows somebody) are not supported, and do nothing
// Without graphics. The rules follow CameraBehavior.cpp, CameraPointAttractBehavior.cpp, CameraPathBehavior.cpp, CameraCircleBehavior.cpp and BlendedCamera.cpp of Vexx
// Decompiled. See docs/notes/scenes.md.
#pragma once

#include "files/matrix.hpp"
#include "files/vector.hpp"
#include "game/level_effects.hpp"
#include "game/level_links.hpp"

#include <cstddef>
#include <optional>
#include <vector>

namespace vexxed {

// Goes from one value to another, slowly at both ends
class EasedValue {
public:
  explicit EasedValue(float value) : m_from(value), m_to(value) {}
  void Go(float to, float seconds);
  void Update(float seconds) { m_time += seconds; }
  float Get() const;
  float Goal() const { return m_to; }

private:
  float m_from, m_to, m_duration = 0, m_time = 0;
};

class CameraShots {
public:
  struct Shot {
    Vector eye{}, lookAt{};
    float roll = 0;         // degrees
    float fieldOfView = 60; // degrees from the top to the bottom of the picture
    Matrix View() const;    // from the level to the camera
  };

  explicit CameraShots(const LinkedLevel& level);

  void Handle(const LinkEvent& event); // "Camera"
  // Once a frame, after the links. `usual`: the camera without a scene. Nothing if that is all there is to show
  std::optional<Shot> Update(float seconds, const LevelLinks& links, const Shot& usual);
  // Whether a scene has the camera, so that the player cannot turn it
  bool IsActive() const;

private:
  struct Attractor {
    std::size_t object;
    float strongest = 1, toStrongest = 0, toOff = 0;
    bool pullsTarget = false, isCinematic = false;
    bool isCircle = false;
    bool holdsPlayer = true; // he cannot turn the camera meanwhile
    std::optional<LevelPath> path{}; // of the length 1
    float radius = 0, above = 0, mostBeside = 0; // of a circle; degrees
    float angle = 0; // where the camera is on it now, around the vertical axis
    bool isOn = false;
    EasedValue strength{0};
    Vector place{}; // where it pulls to at this moment
  };
  struct Pull {
    Vector point;
    float weight;
    int priority;
  };

  // `usual`: what the camera would do without attractors
  Vector Blend(bool ofTarget, const Vector& usual) const;
  void Circle(Attractor& one, float seconds, const LevelLinks& links, const Shot& usual) const;
  void StepEye(const Vector& wanted);
  void StepTarget(const Vector& wanted);

  std::vector<Attractor> m_attractors;
  EasedValue m_roll{0}, m_width{kUsualWidth}; // degrees; `m_width`: from the left to the right of a 4:3 picture
  static const float kUsualWidth;
  bool m_hasEye = false, m_hasTarget = false; // they are not (or not yet again) where they usually are
  Vector m_eye{}, m_speed{}, m_target{}, m_lastWanted{};
  std::array<Vector, 3> m_steps{}; // of the target, the last ones
  std::size_t m_step = 0;
  float m_waiting = 0; // time that is less than a step
};

} // namespace vexxed

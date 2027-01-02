// The camera of scripted scenes: objects of the kind "CameraAttractor" pull it, or the point where it looks, to themselves
// while the links have turned them on. The event "Camera" lets it lean and changes how much it shows.
//
// Settings of an attractor, of its type and then its own:
//   MAXSTRENGTH  1 pulls it all the way             AFFECTSTARGET  it pulls the point where the camera looks
//   TIMETOREACHMAXSTRENGTH  seconds; 0 is a cut      TIMETOTURNOFF  the same at the end; below 0 is a cut
//   CINEMATICPRIORITY  it is stronger than those without it
//   PLAYERCAMERAHORZOFFSET, PLAYERCAMERAVERTOFFSET  with AFFECTSTARGET: the camera also goes so far behind Vexx, seen from the object, and so
//                   far above that line. So both are in the picture. Only if both are above 0
// An object of the kind "CameraCircle" pulls the camera to a circle around itself, on the side where Vexx is:
//   SCALE  the width of the circle                    PLAYERVERTICALDIFFERENCE  how far the camera is above him
//   MAXYAWDIFFERENCE  by how many degrees it may be beside him      CAMERAYLOCKED 1  it is as high as the object instead
//   ADDITIONALRADIUS  above 0: the camera is so far behind him instead of on the circle; MINIMUMRADIUS: at least so far from the middle
// An object of the kind "CameraPath" is an attractor that moves along its path. A "LineMonitor" tells it how far, see sensors.hpp.
//   BEHAVIOR  0, or 2: it slides along the path by itself, and keeps 4 to 6 metres from the point where the camera looks. 1 is not used
// An object of the kind "CameraVector" keeps the camera at the same distance and side of whom it follows: as deep as the object, behind it.
// For all of them:
//   PREVENTUSERCAMERACONTROL 0  the player can still turn the camera. Then they let go of it
//   TURNBACKONCOUNTDOWN  so many seconds after he has turned it they take it again; 0 or less: they do not
//   CAMCOLLISIONWHILEACTIVE 1  walls stop the camera (only "CameraVector")
// Without graphics. The rules follow CameraBehavior.cpp, CameraPointAttractBehavior.cpp, CameraPathBehavior.cpp, CameraCircleBehavior.cpp, CameraVectorBehavior.cpp and BlendedCamera.cpp of Vexx
// Decompiled. See docs/notes/scenes.md.
#pragma once

#include "collision/solid_world.hpp"
#include "files/matrix.hpp"
#include "files/vector.hpp"
#include "game/level_effects.hpp"
#include "game/level_links.hpp"

#include <cstddef>
#include <optional>
#include <utility>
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
  // What the camera follows, and the walls. Without walls, nothing stops it
  struct Surroundings {
    Vector followed{};
    const SolidWorld* world = nullptr;
    bool stands = false;   // the usual camera may not move, so its place does not count beside the points that pull
    bool hasFocus = true;  // it follows somebody
  };
  // Once a frame, after the links. `usual`: the camera without a scene. Nothing if that is all there is to show
  std::optional<Shot> Update(float seconds, const LevelLinks& links, const Shot& usual, const Surroundings& around);
  // Once a frame, before Update: whether the player turns the camera now
  void SetPlayerTurns(bool turns);
  // CBlendedCamera::DoNextLookAtPosition: briefly softens look-at transitions.
  void SoftLookAt(float seconds = 0.07f) { m_softLookAtTime = std::max(m_softLookAtTime, seconds); }
  // From here the usual camera goes on, because something has just let go of it. Only once
  std::optional<Vector> TakeEnd() { return std::exchange(m_end, std::nullopt); }
  // Whether a scene has the camera, so that the player cannot turn it
  bool IsActive() const;

private:
  struct Attractor {
    std::size_t object;
    float strongest = 1, toStrongest = 0, toOff = 0;
    bool pullsTarget = false, isCinematic = false;
    bool isCircle = false;
    bool holdsPlayer = true; // he cannot turn the camera meanwhile
    std::optional<LevelPath> path{}; // of the length 1, or by distance if it slides
    bool slides = false;
    float along = 0; // metres
    float radius = 0, above = 0, mostBeside = 0, behind = 0, leastRadius = 0; // of a circle; `mostBeside`: degrees
    bool staysLevel = false;
    float angle = 0; // where the camera is on it now, around the vertical axis
    std::optional<Vector> offset{}; // of a "CameraVector", from what the camera follows
    bool hitsWalls = false;
    float fromVexx = 0, overVexx = 0; // where it wants the camera while it pulls the target; 0: nowhere
    std::optional<Vector> behindVexx{};
    float backAfter = 0; // seconds
    bool wasOn = false;  // what the links wanted
    bool isOn = false;   // also not while the player has the camera
    bool waits = false;  // for the player to stop turning
    float back = 0;      // until it takes the camera again; 0: it does not
    EasedValue strength{0};
    Vector place{}; // where it pulls to at this moment
  };
  struct Pull {
    Vector point;
    float weight;
    int priority;
  };

  // `usual`: what the camera would do without attractors
  Vector Blend(bool ofTarget, const Vector& usual, bool countsUsual) const;
  void Switch(Attractor& one, bool isOn, bool& cutsEye, bool& cutsTarget);
  void Circle(Attractor& one, float seconds, const LevelLinks& links, const Shot& usual, const Vector& followed) const;
  static void Slide(Attractor& one, float seconds, const Vector& lookAt);
  static Vector BehindVexx(const Attractor& one, const Surroundings& around);
  void StepEye(const Vector& wanted, const SolidWorld* world, bool collides);
  void StepTarget(const Vector& wanted);

  std::vector<Attractor> m_attractors;
  bool m_playerTurns = false, m_playerTurned = false; // now and in the frame before
  std::optional<Vector> m_end;
  EasedValue m_roll{0}, m_width{kUsualWidth}; // degrees; `m_width`: from the left to the right of a 4:3 picture
  static const float kUsualWidth;
  bool m_hasEye = false, m_hasTarget = false; // they are not (or not yet again) where they usually are
  Vector m_eye{}, m_speed{}, m_target{}, m_lastWanted{};
  std::array<Vector, 3> m_steps{}; // of the target, the last ones
  std::size_t m_step = 0;
  float m_softLookAtTime = 0;
  float m_waiting = 0; // time that is less than a step
};

} // namespace vexxed

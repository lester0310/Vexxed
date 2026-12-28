// The player looks around over Vexx's shoulder, while he stands still or hangs from a bar. It follows FirstPersonAdvance, MonkeyBarLook, TurnBodyInFirstPersonMode and
// UpdateFPCameraPosition in PlayerObject.cpp of Vexx Decompiled, and FirstPersonOn and FirstPersonOff in JinxedCamera.cpp.
#pragma once

#include "collision/solid_world.hpp"
#include "files/vector.hpp"

#include <optional>

namespace vexxed {

class LookAround {
public:
  struct Turn {
    float right = 0, up = 0;               // from -1 to 1, as long as a stick or key is held
    float degreesRight = 0, degreesUp = 0; // at once, from the mouse
  };
  struct Limits { // CPlayerLookParameters
    float pitchDown = -60, pitchRate = 120, yawMax = 90, yawRate = 90;
  };

  // `barSide`: he hangs from a bar, and the view is at his right (1) or left (-1). `onWater`: FirstPersonWaterSetup
  void Start(float yaw, const Vector& eye, const Vector& lookAt, int barSide = 0, bool onWater = false);
  void End() { m_isEnding = m_isOn; }
  void Stop() { m_isOn = m_isEnding = false; } // at once, because something happens to him
  bool IsOn() const { return m_isOn; }

  // A step of the game. Returns the new yaw of his body: it follows the view. When it is there again after End, this stops.
  float Step(const SolidWorld& world, const Vector& position, float yaw, const Turn& turn, const Limits& limits);
  float Step(const SolidWorld& world, const Vector& position, float yaw, const Turn& turn) { return Step(world, position, yaw, turn, {}); }
  bool TurnsBody() const { return m_isTurning; }
  // Between the view of the usual camera and this one
  void Blend(Vector& eye, Vector& lookAt) const;
  float Yaw() const { return m_yaw; }
  float Pitch() const { return m_pitch; }

private:
  void Follow(const SolidWorld& world, const Vector& position);

  bool m_isOn = false, m_isEnding = false, m_isTurning = false, m_onWater = false;
  int m_barSide = 0;
  float m_yaw = 0, m_pitch = 0, m_bodyYaw = 0, m_turnSpeed = 0;
  float m_part = 0; // 0: all of the usual camera, 1: all of this one
  Vector m_eye{}, m_lookAt{}, m_position{};
};

} // namespace vexxed

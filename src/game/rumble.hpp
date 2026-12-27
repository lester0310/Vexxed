// The controller vibrates, for example when something heavy lands. The motor of a GameCube controller is only on or off, so a weak
// vibration is one with pauses. Without hardware: the caller switches the motor.
// The rules follow CLevel::ActivateRumble and INPUT_UpdateRumble (GC_Input.cpp) of Vexx Decompiled.
#pragma once

#include "files/links.hpp"
#include "files/vector.hpp"

namespace vexxed {

class Rumble {
public:
  // The event "Rumble" of an object at `position`. One that is weaker than what is there now changes nothing.
  void Start(const LinkParameters& values, const Vector& position, const Vector& vexx);
  // The event "RmblAD"
  void Handle(const LinkParameters& values);
  void Stop() { m_strength = 0; }
  // Returns whether the motor is on now.
  bool Update(float seconds);
  // Whether the player does something, once a frame. New vibrations are weaker after 2 seconds without that, and none come after 5: the
  // controller may lie on a table. CGameControllers::Update
  void Watch(bool isUsed, float seconds) { m_idle = isUsed ? 0 : m_idle + seconds; }

private:
  float m_strength = 0; // from 0 to 1; 0: nothing vibrates
  float m_left = 0;     // seconds
  float m_idle = 0;     // seconds since the player did something
  float m_untilStep = 0, m_charge = 0;
  bool m_isOn = false, m_isPaused = false;
};

} // namespace vexxed

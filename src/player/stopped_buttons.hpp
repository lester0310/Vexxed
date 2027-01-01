// The time in which the buttons do nothing, but the stick still moves Vexx: while the first Sumo pulls him, and after a tackle.
// It follows m_allowedActions and the pending button presses in PlayerObject.cpp of Vexx Decompiled: a button that is pressed then
// waits for a moment, and is forgotten if the time does not end before.
#pragma once

#include "player/vexx.hpp"

#include <utility>

namespace vexxed {

class StoppedButtons {
public:
  void Stop(bool areStopped) { m_areStopped = areStopped; }
  bool AreStopped() const { return m_areStopped; }

  // Takes the buttons out of the controls of one step, or gives back those that still wait.
  void Apply(VexxControls& controls) {
    const bool pressesCrouch = !std::exchange(m_heldCrouch, controls.crouchHeld) && controls.crouchHeld;
    if (!controls.crouchHeld)
      m_ignoresCrouch = false;
    m_jump.Count(controls.jump), m_attack.Count(controls.attack), m_crouch.Count(pressesCrouch);
    if (m_areStopped) {
      m_hasWaited = true;
      m_ignoresCrouch = m_ignoresCrouch || pressesCrouch; // he stays crouched if he was before
      controls.jump = controls.attack = false;
    } else if (std::exchange(m_hasWaited, false)) {
      controls.jump = m_jump.Waits();
      controls.attack = m_attack.Waits();
      m_ignoresCrouch = m_ignoresCrouch && !m_crouch.Waits();
    }
    controls.crouchHeld = controls.crouchHeld && !m_ignoresCrouch;
  }

private:
  struct Press {
    float age = 1000; // seconds
    void Count(bool isPressed) { age = isPressed ? 0 : age + Vexx::kStep; }
    bool Waits() const { return age < 0.3f; } // fPLAYER_BUTTON_PRESS_DECAY_TIME
  };
  Press m_jump, m_attack, m_crouch;
  bool m_areStopped = false, m_hasWaited = false, m_heldCrouch = false, m_ignoresCrouch = false;
};

} // namespace vexxed

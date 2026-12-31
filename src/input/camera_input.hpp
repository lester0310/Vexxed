// Moves Vexx and the camera with the keyboard, the mouse or a controller.
#pragma once

#include "input/controller_watch.hpp"
#include "input/touch_controls.hpp"
#include "menu/control_settings.hpp"
#include "video/flying_camera.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_haptic.h>

#include <bitset>

namespace vexxed {

class CameraInput {
public:
  // Call this after Aurora has started, and before the other functions.
  // `catchesMouse`: whether a click into the window catches the mouse, see CatchMouse
  explicit CameraInput(bool catchesMouse);

  static const char* Help();
  static const char* PlayHelp();
  static const char* MenuHelp();

  void Handle(const SDL_Event& event);
  void SetSettings(const ControlSettings& settings) { m_settings = settings; }

  // The mouse turns the camera without a button, and its pointer is hidden. Escape or another window sets it free, and a click
  // into the window catches it again.
  void CatchMouse(bool isCaught);
  void AllowCatching(bool isAllowed) { m_catchesMouse = isAllowed; }

  // What the player asks for at this moment. Call it once for each frame.
  CameraControls Read();

  // Switches the motor of the controller. Call it once for each frame.
  void Rumble(bool isOn);
  // The buttons for fingers. On a computer they appear when a finger touches the screen.
  TouchControls touch;
  void ShowTouch(); // from the beginning, if there is a touchscreen
  // For a run without a player, whose script moves fingers: adds what the buttons and the stick say, and shows them, in the style of a phone.
  void AddTouch(CameraControls& controls);
  bool HasController() const { return m_hasPad; }
  bool ShowsPosition() const { return m_showsPosition; } // turned on and off with the key left of 1, or F3

private:
  void ShakePhone(float strength, int milliseconds);
  SDL_Haptic* m_phoneMotor = nullptr; // open until the program ends
  bool m_lookedForMotor = false;
  ControlSettings m_settings;
  int m_padChannel = 0;
  bool m_hasPad = false;
  bool m_rumbles = false;
  ControllerWatch m_controller;
  bool m_catchesMouse, m_hasMouse = false;
  std::bitset<SDL_SCANCODE_COUNT> m_held; // the keys, by their place on the keyboard
  std::bitset<SDL_SCANCODE_COUNT> m_tapped; // pressed since the last frame: a remote control or Android's Back lets go of them at once
  bool m_mouseLeftHeld = false, m_mouseRightHeld = false;
  float m_mouseRight = 0, m_mouseUp = 0;  // since the last frame, in degrees
  float m_wheel = 0;
  bool m_reset = false, m_walls = false, m_view = false, m_playing = false, m_times = false, m_jump = false, m_attack = false, m_claws = false, m_look = false, m_behind = false, m_confirm = false, m_flyToggle = false, m_changeModel = false, m_toggleFullscreen = false; // pressed since the last frame
  bool m_showsPosition = false;
  unsigned m_buttons = 0;                 // that were held on the controller in the last frame
  bool m_lrHeld = false;                  // L+R chord edge detection for Fly mode toggle

  void HandleFinger(const SDL_TouchFingerEvent& event);
  void ReadTouch(CameraControls& controls, bool usesPad);
  bool IsHeld(KeyCode code) const;
  bool MatchesKey(KeyCode code, SDL_Scancode scancode) const;
  bool MatchesMouse(KeyCode code, std::uint8_t button) const;
  bool IsShortcut(const SDL_KeyboardEvent& key) const;
};

} // namespace vexxed

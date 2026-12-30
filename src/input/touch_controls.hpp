// Buttons and a stick on the screen, for fingers. Without graphics and without SDL; video/touch_overlay draws them.
//
//   touch.SetArea(window, safe);  touch.SetMode(...);
//   for each event: touch.Down(finger, x, y), Move or Up
//   each frame: touch.AddTo(controls, settings);  in a menu also touch.TakeFinger();
//
// All places are in the units of the screen, see video/picture.hpp: it is 480 high, and a wide one goes on at both sides of 0 to 640.
#pragma once

#include "menu/control_settings.hpp"
#include "menu/menu_finger.hpp"
#include "video/flying_camera.hpp"

#include <bitset>
#include <cstdint>
#include <optional>
#include <vector>

namespace vexxed {

enum class TouchButton { Jump, Attack, Crouch, Claws, Look, Pause, Up, Down, Left, Right, A, B, X, Y, L, R };
constexpr std::size_t kTouchButtons = 16;

class TouchControls {
public:
  enum class Mode { Play, Menu, Page }; // Page: that of the settings, which also uses Y, L and R
  enum class Use { Automatic, Always, Never };
  struct Area {
    float left = 0, top = 0, right = 640, bottom = 480;
  };
  struct Place {
    TouchButton button;
    float x, y, radius;
  };
  struct Stick {
    float x, y;           // its middle
    float thumbX, thumbY; // from there, at most kStickRadius
    bool isHeld;
  };
  static constexpr float kStickRadius = 56;

  // `safe`: the part of the window where nothing covers the picture, such as a camera or a round corner
  void SetArea(const Area& window, const Area& safe);
  void SetMode(Mode mode); // The fingers that are down do nothing in the new one.
  void SetUse(Use use) { m_use = use; }

  void Down(std::uint64_t finger, float x, float y); // If nothing is shown, this only shows it.
  void Move(std::uint64_t finger, float x, float y);
  void Up(std::uint64_t finger);
  void Cancel(std::uint64_t finger); // the system has taken it for itself: it was no tap
  void LetGo(); // all of them

  void Show() { m_isShown = true; }
  void Hide(); // the player has taken a controller or a keyboard
  bool IsShown() const { return m_use == Use::Always || (m_use == Use::Automatic && m_isShown); }

  // What the fingers have done since the last call. A button that was let go in the meantime counts once, too.
  void AddTo(CameraControls& controls, const ControlSettings& settings);

  // In a menu: the finger that is beside the buttons, for the entries of the menu. It works also while no buttons are shown.
  std::optional<MenuFinger> TakeFinger();

  // For drawing
  const std::vector<Place>& Places() const { return m_places; }
  bool IsHeld(TouchButton button) const;
  std::optional<Stick> GetStick() const; // nothing: this mode has none

private:
  enum class Role { Nothing, Stick, Camera, Button, Menu };
  struct Finger {
    std::uint64_t id;
    Role role;
    TouchButton button;
    float startX, startY, x, y;
  };

  void Arrange();
  const Place* Find(float x, float y) const;

  Area m_window, m_safe;
  Mode m_mode = Mode::Play;
  Use m_use = Use::Automatic;
  bool m_isShown = false, m_hadBoth = false;
  std::vector<Place> m_places;
  std::vector<Finger> m_fingers;
  std::bitset<kTouchButtons> m_tapped;   // since the last frame
  float m_cameraRight = 0, m_cameraUp = 0; // since the last frame
  std::optional<MenuFinger> m_menuFinger;
};

} // namespace vexxed

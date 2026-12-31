// Buttons and a stick on the screen, for fingers. Without graphics and without SDL; video/touch_overlay draws them.
//
//   touch.SetArea(window, safe);  touch.SetMode(...);  touch.SetHints(what the game says each button would do);
//   for each event: touch.Down(finger, x, y), Move or Up
//   each frame: touch.AddTo(controls, settings);  in a menu also touch.TakeFinger();
//
// There are two styles. Classic, on a computer with a touchscreen, copies a controller: a button for each of its buttons, in levels and in
// menus. Phone is the one of the Android app, and the rest of this text is about it. Menus have no buttons there, because they can be
// tapped (menu/menu_taps), and a level has none while the player only watches: a tap anywhere is A then.
//
// While Vexx is played, the big buttons are Jump, Attack and Crouch. A move that needs two buttons at once on a controller is a flick:
// the thumb comes down on Crouch and slides towards Jump or Attack. The buttons never decide what a press does and never throw one
// away: a button that looks faded still sends its press, because the game remembers a press for a moment.
//
// All places are in the units of the screen, see video/picture.hpp: it is 480 high, and a wide one goes on at both sides of 0 to 640.
#pragma once

#include "input/touch_hints.hpp"
#include "menu/control_settings.hpp"
#include "menu/menu_finger.hpp"
#include "video/flying_camera.hpp"

#include <bitset>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace vexxed {

// Claws: the button of the power, which lights them or puts them out. Camera: puts it behind Vexx. Fly: starts and ends flying, and is there
// only with that cheat.
enum class TouchButton { Jump, Attack, Crouch, Claws, Look, Pause, Up, Down, Left, Right, A, B, X, Y, L, R, Camera, Fly };
constexpr std::size_t kTouchButtons = 18;

class TouchControls {
public:
  enum class Mode { Play, Menu, Page }; // Page: that of the settings, which also uses Y, L and R
  enum class Use { Automatic, Always, Never };
  enum class Style { Classic, Phone };
#ifdef __ANDROID__
  static constexpr Style kUsualStyle = Style::Phone;
#else
  static constexpr Style kUsualStyle = Style::Classic;
#endif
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
  // A flick from Crouch. The way is measured from where the finger came down, so a finger on the edge of the button is no flick yet.
  struct FlickRule {
    float length = 0.45f; // of the way from Crouch to the other button
    float least = 36;     // but not less than this, in the units of the screen for buttons of the usual size: 5 mm on a phone
    float band = 6;       // degrees to each side of the middle between Jump and Attack where a flick is neither
    float outside = 50;   // degrees that a flick may miss its button on the other side
  };
  struct Flick {
    float fromX, fromY, x, y;       // of the finger
    std::optional<TouchButton> aim; // where it points now
    float done;                     // 1: it counts
  };

  // `safe`: the part of the window where nothing covers the picture, such as a camera or a round corner
  void SetArea(const Area& window, const Area& safe);
  void SetMode(Mode mode); // The fingers that are down do nothing in the new one.
  void SetUse(Use use) { m_use = use; }
  void SetStyle(Style style);
  Style GetStyle() const { return m_style; }
  // Whether the buttons of the phone style for playing Vexx are on the screen now, so that the HUD makes room for them
  bool ShowsPlayButtons() const { return IsShown() && m_style == Style::Phone && m_mode == Mode::Play && m_hints.hasVexx && !m_hints.isWatching; }
  // What the game would do with each button now. The pictures follow it; of the input only the flick and swimming do.
  void SetHints(const TouchHints& hints);
  const TouchHints& Hints() const { return m_hints; }
  // How large the buttons of the game are: 1 is right for a phone. A larger screen needs less, or they would be as large as a hand.
  void SetSize(float size);
  void SetFlickRule(const FlickRule& rule) { m_rule = rule; }
  // Of the phone style: how strongly the buttons are drawn, from 0 to 1
  void SetOpacity(float opacity) { m_opacity = opacity; }
  float Opacity() const { return m_style == Style::Phone ? m_opacity : 1; }
  // What the phone should do so that the thumb feels the button, since the last call: a short shake for a press, a longer one for a
  // flick that counts and when the claws light. Nothing in the classic style.
  struct Buzz {
    float strength; // from 0 to 1
    int milliseconds;
  };
  std::optional<Buzz> TakeBuzz() { return std::exchange(m_buzz, std::nullopt); }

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
  const Area& Safe() const { return m_safe; } // without the camera of a phone
  bool IsHeld(TouchButton button) const;
  std::optional<Stick> GetStick() const; // nothing: this mode has none
  std::optional<Flick> GetFlick() const; // a finger is on Crouch, and a flick would count
  // How many flicks have counted so far, and to which button the last one went
  int Flicks() const { return m_flicks; }
  TouchButton LastFlick() const { return m_lastFlick; }

private:
  enum class Role { Nothing, Stick, Camera, Button, Menu };
  struct Finger {
    std::uint64_t id;
    Role role;
    TouchButton button;
    float startX, startY, x, y;
    bool swims = false;   // on Attack: it came down while he was in water. A button does not change what it does under a finger.
    bool flicked = false; // it came down on Crouch and is now on the button that it slid to
  };

  void Arrange();
  const Place* Find(float x, float y) const;
  const Place* PlaceOf(TouchButton button) const;
  std::optional<Flick> FlickOf(const Finger& one, float x, float y) const;

  Area m_window, m_safe;
  Mode m_mode = Mode::Play;
  Use m_use = Use::Automatic;
  bool m_isShown = false;
  TouchHints m_hints;
  float m_opacity = 1;
  std::optional<Buzz> m_buzz;
  void Shake(float strength, int milliseconds);
  Style m_style = kUsualStyle;
  bool m_tappedAnywhere = false; // while the player only watches
  FlickRule m_rule;
  float m_size = 1;
  int m_flicks = 0, m_crouchLeft = 0; // frames for which Crouch still counts as held after a flick
  TouchButton m_lastFlick = TouchButton::Jump;
  std::vector<Place> m_places;
  std::vector<Finger> m_fingers;
  std::bitset<kTouchButtons> m_tapped;   // since the last frame
  float m_cameraRight = 0, m_cameraUp = 0; // since the last frame
  std::optional<MenuFinger> m_menuFinger;
};

} // namespace vexxed

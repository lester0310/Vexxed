// Input from a text file instead of the player, for videos and tests that always run the same way.
//
// Each line says from when until when something is held, in seconds, and how far:
//   0.5 2.0 forward 1
//   1.2 1.5 jump
// Names: forward, right, up, turnright, turnup (from -1 to 1), swim, jump, crouch, attack, slowly, fast,
// look (around, over his shoulder), behind (the camera goes behind him), solids (shows what is solid, or hides it),
// model (Vexx looks as in the movies, or as usual again), confirm (skips a movie). In menus: menuleft, menuright, menuup, menudown, select, back, start, menux, menuy, menul, menur.
// A finger on a touchscreen lies on a place for that time, or slides to a second one. The buttons are then those of the Android app. Places are parts of the window, from its upper left
// corner:
//   1.0 1.4 finger 0.93 0.85 0.94 0.55
// # begins a comment.
#pragma once

#include "input/touch_controls.hpp"
#include "video/flying_camera.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vexxed {

class InputScript {
public:
  // Returns nothing, and a message in `error`, if a line cannot be understood.
  static std::optional<InputScript> Parse(std::string_view text, std::string& error);

  // What is held at this moment. `before`: the moment of the last frame, to find out what was pressed since then;
  // less than 0 for the first one.
  CameraControls At(float before, float now) const;

  // The fingers of the script touch, move and leave the screen, whose corners are `window` in the units of `touch`.
  bool HasFingers() const { return !m_fingers.empty(); }
  void MoveFingers(TouchControls& touch, const TouchControls::Area& window, float before, float now) const;

private:
  struct Finger {
    float from, to, x1, y1, x2, y2;
  };
  std::vector<Finger> m_fingers;
  struct Line {
    float from, to;
    int control;
    float value;
  };
  std::vector<Line> m_lines;
};

} // namespace vexxed

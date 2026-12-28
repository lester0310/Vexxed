// Input from a text file instead of the player, for videos and tests that always run the same way.
//
// Each line says from when until when something is held, in seconds, and how far:
//   0.5 2.0 forward 1
//   1.2 1.5 jump
// Names: forward, right, up, turnright, turnup (from -1 to 1), swim, jump, crouch, attack, slowly, fast,
// look (around, over his shoulder), behind (the camera goes behind him), solids (shows what is solid, or hides it),
// model (Vexx looks as in the movies, or as usual again), confirm (skips a movie). In menus: menuleft, menuright, menuup, menudown, select, back, start, menux, menuy, menul, menur.
// # begins a comment.
#pragma once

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

private:
  struct Line {
    float from, to;
    int control;
    float value;
  };
  std::vector<Line> m_lines;
};

} // namespace vexxed

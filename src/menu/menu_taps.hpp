// Lets fingers use the menus of the game, which only know buttons and a focus. Without graphics.
//
//   each frame, before the links are updated: held = taps.Update(finger, widgets, links, output);
//
// A finger gives the focus to the entry below it, and when it leaves it there, A is pressed. A slider goes to where the finger is or was. The
// pictures of buttons, such as that of B beside the word "Back", are buttons, too. A screen without any of them only waits for a button:
// there, a tap anywhere counts.
#pragma once

#include "game/level_links.hpp"
#include "menu/menu_finger.hpp"
#include "menu/widgets.hpp"

#include <cstddef>
#include <cstdint>

namespace vexxed {

class MenuTaps {
public:
  // The buttons (MenuButton) that the finger holds in this frame. `finger`: null if there is none
  std::uint32_t Update(const MenuFinger* finger, const Widgets& widgets, LevelLinks& links, LevelLinks::Output& output);

private:
  std::uint32_t Slide(const Widgets& widgets, const LevelLinks& links);

  std::size_t m_entry = LevelLinks::kNone; // that the finger has touched first
  std::uint32_t m_buttons = 0;             // the same for a picture of a button, or for a screen that waits
  std::size_t m_slider = LevelLinks::kNone; // that is on its way to m_slideTo, also after the finger has gone
  float m_slideTo = 0, m_pointer = 0;       // where its pointer was in the last frame
  int m_stuck = 0;                          // frames since the pointer has moved
};

} // namespace vexxed

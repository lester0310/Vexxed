// Lets fingers use the pages with the settings. Without graphics: the page says where it has drawn its rows.
//
// A tap chooses a row, and a tap on the chosen one changes it: the arrows go to one side, the rest does what A does. The value of a large
// row changes at once. A finger that goes up or down moves through the rows.
//
// While fingers play, the rows of a page are large, and the page is longer than the screen. Then it scrolls like any other list of a phone:
// the choice stays, and the list runs on when the finger lets go.
#pragma once

#include "menu/menu_finger.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace vexxed {

struct PageLayout {
  struct Row {
    std::size_t number;
    float top, bottom;
    float value;               // where the value begins
    float less = 0, more = 0;  // the middle of the arrows; 0: there is none now. Those of a row that is not chosen count, too
    enum class Tap : std::uint8_t { Value, AtOnce, Careful } tap = Tap::Value; // Careful: it must be chosen first
  };
  struct Part { // a tab, or the words of a button
    float left, top, right, bottom;
    std::uint32_t buttons = 0; // MenuButton
  };
  std::vector<Row> rows;
  std::vector<Part> tabs, hints;
  // Of a list that scrolls: what is seen of it, and how high it and one row are. Height 0: it does not
  float viewTop = 0, viewBottom = 0, height = 0, step = 0;
  std::size_t focus = 0, count = 0; // of the rows, also of those that are not visible
  std::uint32_t anywhere = 0;       // not 0: only this button counts, wherever the finger is
  float left = 0, right = 0;        // of the page. A tap beside it closes it, like B; both 0: it does not
  bool isAsking = false;            // only the hints count
};

class PageTaps {
public:
  struct Wish {
    std::optional<std::size_t> tab, focus; // the number of the new one
    std::uint32_t buttons = 0;             // pressed for this frame
  };
  // Once a frame. `finger`: null if there is none
  Wish Update(const MenuFinger* finger, const PageLayout& page, float seconds = 0);
  // How far the list has moved up. The page draws its rows there.
  float Scroll() const { return m_scroll; }
  void Restart() { m_scroll = m_speed = 0, m_lastFocus = 0; } // another page is shown

private:
  Wish Tap(const MenuFinger& finger, const PageLayout& page) const;

  void MoveList(const MenuFinger* finger, const PageLayout& page, float seconds);

  bool m_isDrag = false, m_isOnList = false;
  float m_scroll = 0, m_speed = 0; // units, and units in a second
  float m_lastY = 0;
  std::size_t m_lastFocus = 0;
  std::size_t m_startFocus = 0;
};

} // namespace vexxed

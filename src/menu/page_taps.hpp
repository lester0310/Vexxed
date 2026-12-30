// Lets fingers use the pages with the settings. Without graphics: the page says where it has drawn its rows.
//
// A tap chooses a row, and a tap on the chosen one changes it: the arrows go to one side, the rest does what A does. The value of a large
// row changes at once. A finger that goes up or down moves through the rows.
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
    float less = 0, more = 0;  // the middle of the arrows; 0: there is none now
    enum class Tap : std::uint8_t { Value, AtOnce, Careful } tap = Tap::Value; // Careful: it must be chosen first
  };
  struct Part { // a tab, or the words of a button
    float left, top, right, bottom;
    std::uint32_t buttons = 0; // MenuButton
  };
  std::vector<Row> rows;
  std::vector<Part> tabs, hints;
  std::size_t focus = 0, count = 0; // of the rows, also of those that are not visible
  std::uint32_t anywhere = 0;       // not 0: only this button counts, wherever the finger is
  bool isAsking = false;            // only the hints count
};

class PageTaps {
public:
  struct Wish {
    std::optional<std::size_t> tab, focus; // the number of the new one
    std::uint32_t buttons = 0;             // pressed for this frame
  };
  // Once a frame. `finger`: null if there is none
  Wish Update(const MenuFinger* finger, const PageLayout& page);

private:
  Wish Tap(const MenuFinger& finger, const PageLayout& page) const;

  bool m_isDrag = false;
  std::size_t m_startFocus = 0;
};

} // namespace vexxed

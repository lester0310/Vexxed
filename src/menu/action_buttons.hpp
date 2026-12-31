// Which picture stands for a button in the texts and menus while the player uses the buttons of the Android app. Those show moves and no
// letters, so "press A" would mean nothing there: the picture is the one that the player finds on the screen at that moment. With a
// controller or a keyboard, the pictures of the disc stay. Without graphics; video/touch_overlay draws them.
#pragma once

#include "input/touch_hints.hpp"

#include <cstdint>
#include <string_view>
#include <variant>

namespace vexxed {

// Both are set once a frame: the player uses the buttons of the app; and those for Vexx are on the screen now, not only a tap anywhere
inline bool showsActions = false, showsPlayButtons = false;

using ActionPicture = std::variant<TouchIcon, TouchSign>;

// For the picture `button` of a text, from 0 (see Messages::Letter::ButtonOf). The same button does different things, so it depends on the
// text: its file and its number there, which are the same in all languages. An empty name: a text of its own.
ActionPicture ActionInText(std::string_view file, int number, int button);
// For one of the answers of a question, from 1 to 4: Y, X, A, B
ActionPicture ActionOfAnswer(int choice);

// The bits of MenuButton that the picture of a button in a menu stands for; 0: it is none
std::uint32_t MenuButtonOn(std::string_view picture);
ActionPicture ActionInMenu(std::uint32_t button);
// For A in a level, such as at the door of a world: the button Jump, or a tap
ActionPicture ActionInLevel();

} // namespace vexxed

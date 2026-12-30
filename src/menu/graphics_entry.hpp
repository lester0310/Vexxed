// The way from the options menu of the game to the page with the graphics settings, see graphics_page.hpp. Without graphics.
//
// The options menu is a level of the disc, and has no such entry. The port adds one between "Default" and "Save options": a copy of
// "Default" with other links, so it glows, sounds and moves like the others. Its picture is made of letters from the pictures of the
// disc.
#pragma once

#include "game/level_effects.hpp"

#include <string>
#include <string_view>

namespace vexxed {

constexpr std::string_view kGraphicsPage = "port\\graphics"; // what the entry asks for with the event "Level"

// The setting with the picture of a widget, or null
const TextPart* PictureOf(const LinkedLevel::Object& object);

// `lower`: so far below "Default", in the units of the menu. False, and nothing changes, if the menu is not as expected.
bool AddGraphicsEntry(LinkedLevel& options, float lower);

// Shows the button X and `word` at the bottom of the pause menu, between "Select" and "Back". Menus opens the page.
bool AddGraphicsHint(LinkedLevel& pause, const std::string& word);

} // namespace vexxed

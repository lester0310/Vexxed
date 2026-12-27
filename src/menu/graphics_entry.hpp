// The way from the options menu of the game to the page with the graphics settings, see graphics_page.hpp. Without graphics.
//
// The options menu is a level of the disc, and has no such entry. The port adds one between "Default" and "Save options": a copy of
// "Default" with other links, so it glows, sounds and moves like the others. Its picture is made of letters from the pictures of the
// disc.
#pragma once

#include "files/texture.hpp"
#include "game/level_effects.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace vexxed {

constexpr std::string_view kOptionsMenu = "data\\levels\\frontend\\options\\options.atr";
constexpr std::string_view kGraphicsPage = "port\\graphics"; // what the entry asks for with the event "Level"

// False, and nothing changes, if the menu is not as expected.
bool AddGraphicsEntry(LinkedLevel& options);

constexpr std::string_view kPausePage = "data\\levels\\frontend\\pause_screen\\pause_screen.atr";
// Shows the button X and `word` at the bottom of the pause menu, between "Select" and "Back". Menus opens the page.
bool AddGraphicsHint(LinkedLevel& pause, const std::string& word);

// Whether this picture is not on the disc, but comes from MakeGraphicsWord. The names are like those of the disc.
bool IsGraphicsWord(std::string_view name);
// "port\\graphics-light.tga", or "...-dark.tga"; "port\\german\\..." and so on for the other languages.
// `read`: gives a picture of the disc. Returns nothing if one is missing, or not as expected.
std::optional<Texture> MakeGraphicsWord(std::string_view name, const std::function<std::optional<Texture>(const std::string& name)>& read);

} // namespace vexxed

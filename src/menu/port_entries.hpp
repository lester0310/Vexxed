// What the port adds to the menus of the game before they open:
//   - The options get two more entries: the language, and the graphics settings, see graphics_entry.hpp. "Default" goes,
//     and an installed game gets "Change Disc" in its place, see disc_page.hpp.
//   - The pause menu says that a button leads to the graphics settings.
//   - The screen with the flags, which is on the disc but which no link opens, goes on to where it was opened for.
//   - "Extras" in the main menu only shows an advertisement for another game, whose film is not on the European disc, and there the
//     original does not let the player reach it either. "Mods" is in its place, see mods_page.hpp, or nothing if there is no such page.
//     If a mod has a world that a player has made, "Custom Worlds" is above it, see worlds_page.hpp.
#pragma once

#include "game/level_effects.hpp"

#include <string>

namespace vexxed {

constexpr char kOptionsMenu[] = "data\\levels\\frontend\\options\\options.atr";
constexpr char kLanguageMenu[] = "data\\levels\\frontend\\memorycard\\languageselect\\languageselect.atr";
constexpr char kMainMenu[] = "data\\levels\\frontend\\memorycard\\mainmenu\\mainmenu.atr";
constexpr char kModsPage[] = "port\\mods"; // what the entry of the main menu asks for with the event "Level"
constexpr char kWorldsPage[] = "port\\worlds"; // the same
constexpr char kPauseMenu[] = "data\\levels\\frontend\\pause_screen\\pause_screen.atr";

// `name`: of the level, as in the constants above. Other menus stay as they are.
// `language`: of now, see LevelLinks::Language. `afterLanguage`: the menu that comes after the choice of a language
void AddPortEntries(const std::string& name, int language, const std::string& afterLanguage, LinkedLevel& level, bool hasMods = false, bool hasDisc = false,
                    bool hasWorlds = false);

} // namespace vexxed

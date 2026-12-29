// The question behind "Change Disc" in the options: A starts over with the setup screen, B goes back. Without graphics. The copy of the
// game is replaced only once the new one is complete.
#pragma once

#include "menu/port_pages.hpp"

#include <string>

namespace vexxed {

constexpr char kDiscPage[] = "port\\disc"; // what the entry of the options asks for with the event "Level"

// `changed` and `closed` together: the player has asked for it.
PortPageHappened UpdateDiscPage(const LevelLinks::Buttons& buttons);

std::string DiscName(int language);
std::string DiscExplanation(int language);

} // namespace vexxed

// What the game calls the things that Vexx does. The links in his settings use these names.
#pragma once

#include "player/vexx.hpp"

#include <string_view>

namespace vexxed {

std::string_view ModeName(Vexx::Action action);

} // namespace vexxed

// What the game calls the things that Vexx does. The links in his settings use these names.
#pragma once

#include "player/vexx.hpp"

#include <string_view>

namespace vexxed {

std::string_view ModeName(Vexx::Action action);
// `Change mode` of a link, aimed at Vexx: does the port do it, or is it on the list of those that were decided to do nothing
// (docs/notes/links.md, "Poses that links give Vexx")? The original takes every mode of his table. A name that is neither is a gap:
// the mode `idle` was one, and left him hanging in the air under bars that had turned away.
bool KnowsLinkMode(std::string_view mode);

} // namespace vexxed

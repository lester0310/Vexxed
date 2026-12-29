// Pictures of words for the menus that the port sets itself, from letters of the pictures of the disc: "Settings", "Mods" and "Change
// Disc", which the original does not have, "Graphics" for the title of a page, and a few words whose letters are too small on the disc to become sharp. Without graphics.
#pragma once

#include "files/texture.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace vexxed {

// "port\\graphics-light.tga", or "...-dark.tga"; "port\\german\\..." and so on for the other languages. Or the name of a picture of the disc
bool IsMadeWord(std::string_view name);
// `read`: gives a picture of the disc, with letters as large as in the English ones. Returns nothing if one is missing, or not as
// expected.
std::optional<Texture> MakeWord(std::string_view name, const std::function<std::optional<Texture>(const std::string& name)>& read);

} // namespace vexxed

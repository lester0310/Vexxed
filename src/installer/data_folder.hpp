// The folder of the player: game/, saves/, mods/, words/ and settings.txt are in it.
#pragma once

#include <filesystem>

namespace vexxed::installer {

// Empty if the system has none; SDL_GetError() then says why. On Android it is the app's folder on the shared storage, which a computer
// can reach over USB. Uninstalling the app deletes it.
std::filesystem::path DataFolder();

} // namespace vexxed::installer

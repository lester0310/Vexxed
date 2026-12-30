// What the program has to do differently on some systems.
#pragma once

#include <string>

namespace vexxed {

#if defined(__ANDROID__)
constexpr bool kCanChooseFolders = false; // SDL cannot ask for one there
#else
constexpr bool kCanChooseFolders = true;
#endif

// Call first. On Android nobody sees stdout and stderr, so their lines go to the log of the system, with the tag "Vexxed".
void PreparePlatform();

// The name of a file from the picker of the system. Empty: it is that of the path. Android's picker gives no paths.
std::string NameOfChosenFile(const std::string& path);

} // namespace vexxed

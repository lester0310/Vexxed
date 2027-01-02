// Puts the logs of the last starts and crashes, also those of Vexxplorer and the level editor, into one text, which the player can attach to a bug report. See docs/notes/logs.md.
#pragma once

#include <filesystem>
#include <string>

namespace vexxed {

// The crashes come first, and then the newest. `home`: the folder of the player, which becomes "~", because it has the name that the player
// has on this computer. Empty: there are no logs.
std::string JoinLogs(const std::filesystem::path& folder, const std::string& home);
// Such as "vexxed-logs-20270101.txt"
std::string NameOfJoinedLogs();
bool WriteText(const std::filesystem::path& file, const std::string& text);

} // namespace vexxed

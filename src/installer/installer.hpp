// Only the no-path startup goes through setup. Explicit image and folder paths
// continue to use GameDisc directly. Setup copies the files that the port reads out
// of any Vexx disc into the folder of the game, without the private photo.
#pragma once

#include <filesystem>
#include <functional>
#include <stop_token>
#include <string>

namespace vexxed::installer {

enum class Step { Disc, Archive, Movies, Verify };
struct Progress {
  Step step = Step::Disc;
  int percent = 0;
  bool mismatch = false;
  bool extracting = false; // files are being copied
  bool other = false;      // another disc than the European GameCube one
  bool ps2Prototype = false; // missing animations, but the files can still be installed
};

bool Installed(const std::filesystem::path& game);

// Returns an empty string on success. The caller owns the stop token and the
// progress callback runs on the thread that called Install.
std::string Install(const std::string& image, const std::filesystem::path& game, std::stop_token stop,
                    const std::function<void(Progress)>& report);

// `data` is the folder of the player, with game/, saves/ and words/. Puts "game.new" in the place of "game", after a copy of the saved
// games went into backups/. False, with a message in `error` and the old game in its place, if it cannot.
bool ReplaceGame(const std::filesystem::path& data, std::string& error);
// Brings the old game back if a replacement stopped half way.
void RecoverGame(const std::filesystem::path& data);

// Sets the path in UTF-8. Returns false when the player closes setup. `change`: setup also runs when a game is installed, to replace
// it with that of another disc; closing it then keeps the installed one.
bool FindOrInstall(std::string& path, bool change = false);

} // namespace vexxed::installer

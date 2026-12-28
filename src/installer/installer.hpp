// Only the no-path startup goes through setup. Explicit image and folder paths
// continue to use GameDisc directly. Setup extracts the European GameCube disc;
// every other Vexx disc is played from its image, whose path is kept in disc.txt.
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
  bool extracting = false; // only the European GameCube disc is extracted
};

bool Installed(const std::filesystem::path& game);

// Returns an empty string on success. The caller owns the stop token and the
// progress callback runs on the thread that called Install.
std::string Install(const std::string& image, const std::filesystem::path& game, std::stop_token stop,
                    const std::function<void(Progress)>& report);

// Sets the path in UTF-8, of the installed game or of the disc image. Returns false when the player closes setup.
bool FindOrInstall(std::string& path);

} // namespace vexxed::installer

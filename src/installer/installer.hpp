// Only the no-path startup goes through setup. Explicit image and folder paths
// continue to use GameDisc directly.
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
};

bool Installed(const std::filesystem::path& game);

// Returns an empty string on success. The caller owns the stop token and the
// progress callback runs on the thread that called Install.
std::string Install(const std::string& image, const std::filesystem::path& game, std::stop_token stop,
                    const std::function<void(Progress)>& report);

// Sets the path in UTF-8. Returns false when the player closes setup.
bool FindOrInstall(std::string& path);

} // namespace vexxed::installer

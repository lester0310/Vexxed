// Another disc takes the place of the installed one. The old copy stays until the new one is in its place.
#include "installer.hpp"

namespace vexxed::installer {
namespace fs = std::filesystem;

void RecoverGame(const fs::path& data) {
  std::error_code problem;
  if (!fs::exists(data / "game", problem) && fs::exists(data / "game.old", problem))
    fs::rename(data / "game.old", data / "game", problem);
}

bool ReplaceGame(const fs::path& data, std::string& error) {
  const fs::path game = data / "game", fresh = data / "game.new", old = data / "game.old";
  std::error_code problem;
  const auto failed = [&](const char* what) {
    error = std::string(what) + ": " + problem.message();
    return false;
  };
  // Another version may not read the saved games as this one does, so they are kept as they are now.
  if (fs::exists(data / "saves", problem)) {
    fs::create_directories(data / "backups", problem);
    fs::path backup;
    int number = 1;
    do
      backup = data / "backups" / ("saves-before-disc-change-" + std::to_string(number++));
    while (fs::exists(backup, problem));
    fs::copy(data / "saves", backup, fs::copy_options::recursive, problem);
    if (problem)
      return failed("The saved games cannot be backed up");
  }
  fs::remove_all(old, problem);
  if (problem)
    return failed("An older copy of the game cannot be removed");
  fs::rename(game, old, problem);
  if (problem)
    return failed("The installed game cannot be moved");
  fs::rename(fresh, game, problem);
  if (problem) {
    std::error_code ignored;
    fs::rename(old, game, ignored);
    return failed("The new game cannot be moved into place");
  }
  // What was made from the pictures of the old disc, and the old disc itself. Neither matters if it stays.
  fs::remove_all(data / "words", problem);
  fs::remove_all(old, problem);
  return true;
}

} // namespace vexxed::installer

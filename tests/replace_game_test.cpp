#include "installer/installer.hpp"

#include <cstdio>
#include <fstream>

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(condition) \
  do { if (!(condition)) { std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

int main() {
  const fs::path data = fs::temp_directory_path() / "vexxed-replace-test";
  fs::remove_all(data);
  const auto write = [&](const char* name, const char* text) {
    fs::create_directories((data / name).parent_path());
    std::ofstream(data / name) << text;
  };
  const auto read = [&](const char* name) {
    std::string text;
    std::ifstream(data / name) >> text;
    return text;
  };
  write("game/disc", "old");
  write("saves/one", "saved");
  write("words/word", "picture");
  write("game.new/disc", "new");
  std::string error;
  CHECK(vexxed::installer::ReplaceGame(data, error));
  CHECK(read("game/disc") == "new" && !fs::exists(data / "game.new") && !fs::exists(data / "game.old"));
  CHECK(read("saves/one") == "saved" && read("backups/saves-before-disc-change-1/one") == "saved");
  CHECK(!fs::exists(data / "words"));

  CHECK(!vexxed::installer::ReplaceGame(data, error)); // there is no new one
  CHECK(!error.empty() && read("game/disc") == "new");

  fs::rename(data / "game", data / "game.old"); // as if it stopped half way
  vexxed::installer::RecoverGame(data);
  CHECK(read("game/disc") == "new");
  fs::remove_all(data);
  if (failures == 0)
    std::puts("replace_game: ok");
  return failures == 0 ? 0 : 1;
}

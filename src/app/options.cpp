#include "app/options.hpp"

#include "app/settings_keeper.hpp"
#include "files/mods.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace vexxed {

bool ReadOptions(int argc, char* argv[], Options& options) {
  for (int i = 1; i < argc; ++i) {
    const std::string name = argv[i];
    const char* value = i + 1 < argc ? argv[i + 1] : nullptr;
    if (name.rfind("--", 0) != 0) {
      options.disc = name;
      continue;
    }
    if (name == "--times" || name == "--silent" || name == "--no-bars" || name == "--headless") {
      (name == "--times" ? options.times : name == "--silent" ? options.silent : name == "--headless" ? options.headless : options.noBars) = true;
      continue;
    }
    if (name == "--change-disc") {
      options.changeDisc = true;
      continue;
    }
    if (name == "--no-mods" || name == "--god" || name == "--fly") {
      (name == "--no-mods" ? options.noMods : name == "--god" ? options.god : options.fly) = true;
      continue;
    }
    if (name == "--inside" || name == "--collision" || name == "--play" || name == "--benchmark") { // the ones without a value
      (name == "--inside" ? options.inside : name == "--collision" ? options.collision : options.play) = true;
      options.benchmark = options.benchmark || name == "--benchmark"; // Vexx runs, so this also plays
      continue;
    }
    if (value == nullptr)
      return false;
    if (name == "--frames")
      options.frames = std::strtol(value, nullptr, 10);
    else if (name == "--texture")
      options.texture = value;
    else if (name == "--text")
      options.text = value;
    else if (name == "--model")
      options.model = value;
    else if (name == "--level")
      options.level = value;
    else if (name == "--effect")
      options.effect = value;
    else if (name == "--movie")
      options.movie = value;
    else if (name == "--language") {
      const auto language = FindLanguage(value);
      if (!language)
        return false;
      options.language = *language;
    } else if (name == "--animation")
      options.animation = value;
    else if (name == "--expression")
      options.expression = value;
    else if (name == "--time")
      options.time = std::strtof(value, nullptr);
    else if (name == "--day")
      options.daySeconds = std::strtof(value, nullptr);
    else if (name == "--hour") {
      options.hour = std::strtof(value, nullptr);
      options.values.push_back({{"data\\history\\game.hst", 67}, static_cast<int>(*options.hour / 24 * 1000)}); // Vexx turns the clock to it
    } else if (name == "--turn")
      options.turn = std::strtof(value, nullptr);
    else if (name == "--turn-speed")
      options.turnSpeed = std::strtof(value, nullptr);
    else if (name == "--line")
      options.line = std::strtol(value, nullptr, 10);
    else if (name == "--screenshot")
      options.screenshot = value;
    else if (name == "--window") {
      auto& [width, height] = options.window.emplace();
      if (std::sscanf(value, "%u,%u", &width, &height) != 2 || width == 0 || height == 0)
        return false;
    } else if (name == "--record")
      options.record = value;
    else if (name == "--height") {
      if ((options.height = std::atoi(value)) < 1)
        return false;
    } else if (name == "--path")
      options.path = value;
    else if (name == "--input")
      options.input = value;
    else if (name == "--from") {
      auto& [position, degrees] = options.from.emplace();
      if (std::sscanf(value, "%f,%f,%f,%f", &position[0], &position[1], &position[2], &degrees) != 4)
        return false;
    } else if (name == "--entrance")
      options.entrance = value;
    else if (name == "--trail")
      options.trail = value;
    else if (name == "--trace")
      options.trace = value;
    else if (name == "--trace-objects")
      options.traceObjects = value;
    else if (name == "--watch")
      options.watch = value;
    else if (name == "--steer")
      options.steer = value;
    else if (name == "--saves")
      options.saves = value;
    else if (name == "--mod")
      options.mods.emplace_back(value);
    else if (name == "--value") {
      const std::string text = value;
      const std::size_t last = text.rfind(','), first = last == std::string::npos || last == 0 ? std::string::npos : text.rfind(',', last - 1);
      if (first == std::string::npos)
        return false;
      options.values.push_back({{"data\\history\\" + text.substr(0, first) + ".hst", std::atoi(text.c_str() + first + 1)}, std::atoi(text.c_str() + last + 1)});
    } else if (name == "--menu")
      options.menu = value;
    else if (name == "--new-version")
      options.newVersion = value;
    else if (name == "--sound")
      options.sound = value;
    else
      return false;
    ++i;
  }
  if (options.play && options.level.empty())
    return false;
  if (options.menu.empty() && options.texture.empty() && options.text.empty() && options.model.empty() &&
      options.effect.empty() && options.movie.empty() && options.level.empty() && options.sound.empty())
    options.menu = kFirstMenu;
  if (options.menu == "-")
    options.menu.clear();
  return true;
}

std::shared_ptr<GameDisc> OpenDisc(const std::string& path, std::string& error) {
  static std::weak_ptr<GameDisc> open;
  std::shared_ptr<GameDisc> disc = open.lock();
  if (!disc) {
    disc = GameDisc::Open(path, error);
    open = disc;
  }
  return disc;
}

std::filesystem::path ModsFolder(const Options& options) {
  const std::filesystem::path saves = options.noMods || options.benchmark ? std::filesystem::path() : SaveFolder(options);
  return saves.empty() ? saves : saves.parent_path() / "mods";
}

void AttachMods(const Options& options, GameFiles& files, bool log) {
  std::vector<ModInfo> mods;
  if (const std::filesystem::path folder = ModsFolder(options); !folder.empty())
    mods = DiscoverMods(folder);
  if (!options.noMods && !options.benchmark)
    for (const std::string& path : options.mods)
      if (ModInfo mod = ReadModInfo(path); mod.enabled)
        mods.push_back(std::move(mod));
  std::vector<std::filesystem::path> folders;
  for (const ModInfo& mod : mods) {
    folders.push_back(mod.root);
    if (log)
      std::printf("Loaded mod: %s (%s)\n", mod.name.c_str(), PathToText(mod.root).c_str());
  }
  files.SetModFolders(std::move(folders));
}

} // namespace vexxed

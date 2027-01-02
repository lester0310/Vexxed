#pragma once

#include "app/options.hpp"
#include "app/version_check.hpp"
#include "audio/mixer.hpp"
#include "files/game_disc.hpp"
#include "files/game_files.hpp"
#include "game/level_links.hpp"
#include "menu/menus.hpp"
#include "menu/update_notice.hpp"
#include "mods/mod_library.hpp"
#include "movies/movie_player.hpp"
#include "scene/scene.hpp"

#include <dolphin/mtx.h>

#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <string>

namespace vexxed {

// The menus of the game, with their own files and sounds: they outlive the levels.
struct MenuPart {
  GameFiles files;
  TextureCache cache;
  std::unique_ptr<Scene::Sounds> sounds; // null: silent
  std::unique_ptr<ModLibrary> mods; // null: the game does not use them now
  std::unique_ptr<Menus> menus;
  std::unique_ptr<MoviePlayer> movie; // null: none plays
  std::uint32_t held = 0; // buttons in the last frame

  explicit MenuPart(GameFiles opened) : files(std::move(opened)) {}

  static std::unique_ptr<MenuPart> Open(const Options& options, std::string& error);
  void PlayMovie(const std::string& name, float volume); // an empty name stops it
  void PauseMovie(bool paused);
  void Update(float seconds, std::uint32_t buttons, const std::optional<MenuFinger>& finger);
  // The page "Help", and the notice that there is a newer version. `looksForUpdates` must stay where it is. `isPlayed`: a player is there, so the
  // program may ask GitHub.
  void OfferHelp(bool& looksForUpdates, bool isPlayed);
  void DrawNotice(); // after the menus
  void Drop(const std::string& path); // on the window: a mod, while its page is open

private:
  void ChooseMod(bool isFolder);
  void UpdateMods();
  void SaveLogs();
  void UpdateHelp();
  std::string ShownVersion() const; // in the notice; empty: there is none now

  std::shared_ptr<GameDisc> disc;
  Options options;
  std::future<std::string> chosenMod; // while a window asks for it. Empty: none
  std::future<std::string> logsFile; // the same, for the file with the logs
  HelpPage::Saving savingLogs = HelpPage::Saving::No;
  VersionCheck versionCheck{VEXXED_VERSION};
  std::unique_ptr<UpdateNotice> notice;
  const bool* looksForUpdates = nullptr;
  bool asksGitHub = false;
  unsigned modsVersion = 0;           // of those that `files` has
};

// What the player has chosen in the options. The event "Snd" of that menu does the same in the original.
void SetVolumes(const LevelLinks::SavedValues& saved, Mixer& mixer);
bool AllowsRumble(const LevelLinks::SavedValues& saved);
// The camera behind the main menu: it stands where one attractor is, and looks at another one.
void SetUpMenuCamera(const Scene& scene, Mtx view);

} // namespace vexxed

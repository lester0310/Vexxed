#pragma once

#include "app/options.hpp"
#include "game/cheats.hpp"
#include "game/level_links.hpp"
#include "menu/control_settings.hpp"
#include "menu/graphics_page.hpp"
#include "menu/settings.hpp"

#include <aurora/aurora.h>
#include <SDL3/SDL_video.h>

#include <chrono>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vexxed {

// Where saved games are. Pictures, clips and tests must not change those of the player, so they save nothing unless --saves says where.
std::filesystem::path SaveFolder(const Options& options);

// Empty if nothing is saved
std::filesystem::path LogFolder(const Options& options);

// That of the computer, if the game has it: see LevelLinks::Language
int SystemLanguage();

// Keeps what the player has chosen for the port in a file, and tells Aurora and the parts that draw what has changed.
class SettingsKeeper {
public:
  // Before Aurora starts. What the command line says counts for this time only.
  explicit SettingsKeeper(const Options& options);

  bool HasFile() const { return !m_file.empty(); }
  void Prepare(AuroraConfig& config) const;
  // After Aurora has started
  static GraphicsPage::Choices FindChoices(SDL_Window* window);
  // Each frame, before it begins. `choosing`: the page is open, so nothing is written yet
  void Update(bool choosing);
  // At the end, too: the player may have changed the size of the window with the mouse.
  void Save();
  // After each frame. Sleeping is not exact, so the last moment is spent awake.
  void WaitForNextFrame();

  int language = 0; // see Menus::chosenLanguage
  GraphicsSettings graphics;
  ControlSettings controls;
  bool looksForUpdates = true;
  Cheats cheats;
  std::map<std::string, std::vector<LevelLinks::LeftBehind>> leftBehind; // for each level, as long as a game is played

private:
  static constexpr std::pair<AuroraBackend, const char*> kSystems[] = {{BACKEND_D3D12, "d3d12"}, {BACKEND_D3D11, "d3d11"}, {BACKEND_METAL, "metal"},
                                                                       {BACKEND_VULKAN, "vulkan"}, {BACKEND_OPENGL, "opengl"}, {BACKEND_OPENGLES, "opengles"}};

  void FollowWindow();

  std::filesystem::path m_file; // empty: nothing is kept
  Settings m_saved;             // what is in the file
  GraphicsSettings m_first;     // what counted at the start
  std::optional<GraphicsSettings> m_shown; // what everybody has been told
  std::chrono::steady_clock::time_point m_windowChanged = std::chrono::steady_clock::now(), m_nextFrame{};
  bool m_wasChoosing = false;
  bool m_forcesWindow = false, m_forcesLines = false, m_forcesEdges = false; // for this time only, see the constructor
  bool m_headless = false;
};

} // namespace vexxed

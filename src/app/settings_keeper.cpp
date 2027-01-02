#include "app/settings_keeper.hpp"

#include "app/platform.hpp"
#include "installer/data_folder.hpp"
#include "video/lava_glow.hpp"
#include "video/material.hpp"
#include "video/picture.hpp"
#include "video/shadow.hpp"

#include <aurora/gfx.h>
#include <dolphin/vi.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_locale.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string_view>
#include <thread>
#include <utility>

namespace vexxed {

std::filesystem::path SaveFolder(const Options& options) {
  if (!options.saves.empty())
    return options.saves;
  if (!options.screenshot.empty() || !options.record.empty() || !options.input.empty() || options.frames != 0 || options.headless)
    return {};
  const std::filesystem::path folder = installer::DataFolder();
  return folder.empty() ? folder : folder / "saves";
}

std::filesystem::path LogFolder(const Options& options) {
  const std::filesystem::path saves = options.benchmark ? std::filesystem::path() : SaveFolder(options);
  return saves.empty() ? saves : saves.parent_path() / "logs";
}

SettingsKeeper::SettingsKeeper(const Options& options) {
  if (const std::filesystem::path folder = options.benchmark ? std::filesystem::path(options.saves) : SaveFolder(options); !folder.empty()) // a benchmark uses only settings that it is told to
    m_file = folder.parent_path() / "settings.txt";
  else
    m_forcesWindow = true; // pictures and measurements always have the same size
  std::error_code unimportant;
  if (!m_file.empty() && std::filesystem::exists(m_file, unimportant))
    m_saved = Settings::Load(m_file);
  else if (!m_file.empty())
    m_saved.graphics = UsualGraphics();
  language = m_saved.language;
  graphics = m_saved.graphics;
  controls = m_saved.controls;
  looksForUpdates = m_saved.looksForUpdates;
  cheats.godMode = options.god;
  cheats.flyMode = options.fly;
  m_forcesWindow = m_forcesWindow || options.window;
  if (m_forcesWindow) {
    const auto [width, height] = options.window.value_or(std::array<std::uint32_t, 2>{1024, 768});
    graphics.windowWidth = static_cast<int>(width);
    graphics.windowHeight = static_cast<int>(height);
    graphics.isFullscreen = false;
  }
  m_forcesLines = options.height > 0;
  m_headless = options.headless;
  if (m_forcesLines)
    graphics.lines = options.height;
  m_forcesEdges = graphics.edgeSamples != 1 && (!options.screenshot.empty() || !options.record.empty());
  if (m_forcesEdges) {
    std::fprintf(stderr, "WARNING: Pictures and clips have no smooth edges: Aurora cannot read them back with anti-aliasing\n");
    graphics.edgeSamples = 1;
  }
  graphics.isFullscreen = graphics.isFullscreen || !kHasWindow;
  m_first = graphics;
}

void SettingsKeeper::Prepare(AuroraConfig& config) const {
  config.vsync = config.vsync && graphics.waitsForScreen;
  config.windowWidth = static_cast<std::uint32_t>(graphics.windowWidth);
  config.windowHeight = static_cast<std::uint32_t>(graphics.windowHeight);
  config.startFullscreen = graphics.isFullscreen;
  if (m_headless) {
    SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1"); // no icon in the Dock, and the program in front stays there
    config.surface.type = AURORA_SURFACE_HEADLESS;
    config.surface.width = config.windowWidth;
    config.surface.height = config.windowHeight;
    config.startFullscreen = false;
  }
  config.msaa = static_cast<std::uint32_t>(graphics.edgeSamples);
  config.maxTextureAnisotropy = 16; // each texture says how much of it, see SetTextureSamples
  for (const auto& [backend, name] : kSystems)
    if (graphics.system == name)
      config.desiredBackend = backend;
}

GraphicsPage::Choices SettingsKeeper::FindChoices(SDL_Window* window) {
  GraphicsPage::Choices choices;
  choices.hasWindow = kHasWindow;
  choices.usual = UsualGraphics();
  SDL_Rect room{};
  if (window && SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &room))
    for (const std::array<int, 2>& size : std::initializer_list<std::array<int, 2>>{{640, 480}, {960, 720}, {1024, 768}, {1280, 720}, {1280, 800}, {1280, 960}, {1440, 900}, {1600, 900}, {1600, 1200}, {1920, 1080}, {1920, 1200}, {2560, 1080}, {2560, 1440}, {2560, 1600}, {3440, 1440}, {3840, 2160}})
      if (size[0] <= room.w && size[1] <= room.h)
        choices.windows.push_back(size);
  std::size_t count = 0;
  const AuroraBackend* const found = aurora_get_available_backends(&count);
  for (const auto& [backend, name] : kSystems)
    if (std::find(found, found + count, backend) != found + count)
      choices.systems.emplace_back(name);
  if (choices.systems.size() > 1)
    choices.systems.insert(choices.systems.begin(), "");
  return choices;
}

void SettingsKeeper::Update(bool choosing) {
  graphics.isFullscreen = graphics.isFullscreen || !kHasWindow; // a key can change it, too
  const GraphicsSettings& now = graphics;
  const auto isNew = [&](auto setting) { return !m_shown || (*m_shown).*setting != now.*setting; };
  FollowWindow();
  if (m_shown && isNew(&GraphicsSettings::waitsForScreen))
    aurora_enable_vsync(now.waitsForScreen);
  if (m_shown && isNew(&GraphicsSettings::isFullscreen)) {
    VISetWindowFullscreen(now.isFullscreen);
    m_windowChanged = std::chrono::steady_clock::now();
  }
  if (m_shown && !now.isFullscreen && (isNew(&GraphicsSettings::windowWidth) || isNew(&GraphicsSettings::windowHeight) || isNew(&GraphicsSettings::isFullscreen))) {
    VISetWindowSize(static_cast<std::uint32_t>(now.windowWidth), static_cast<std::uint32_t>(now.windowHeight));
    VICenterWindow();
    m_windowChanged = std::chrono::steady_clock::now();
  }
  if (isNew(&GraphicsSettings::lines))
    VISetFrameBufferScale(static_cast<float>(now.lines) / kScreenHeight); // 0: as the window
  aurora_set_resampler(static_cast<std::uint32_t>(now.lines) > aurora_get_window_size().native_fb_height ? SAMPLER_AREA : SAMPLER_BILINEAR);
  SetPictureShape(kShapes[static_cast<std::size_t>(now.shape)]);
  SetTextureSamples(now.textureSamples);
  SetReflectionsTurn(now.turnsReflections);
  SetLavaGlow(now.hasLavaGlow);
  SetShadowLines(now.shadowLines);
  m_shown = now;
  if ((std::exchange(m_wasChoosing, choosing) && !choosing) || language != m_saved.language)
    Save();
}

void SettingsKeeper::Save() {
  Settings settings{language, graphics, controls, looksForUpdates};
  GraphicsSettings& wanted = settings.graphics;
  const GraphicsSettings& before = m_saved.graphics;
  // What only the command line has said does not stay, unless the player has changed it since.
  if (m_forcesWindow && wanted.windowWidth == m_first.windowWidth && wanted.windowHeight == m_first.windowHeight && !wanted.isFullscreen) {
    wanted.windowWidth = before.windowWidth;
    wanted.windowHeight = before.windowHeight;
    wanted.isFullscreen = before.isFullscreen;
  }
  if (m_forcesLines && wanted.lines == m_first.lines)
    wanted.lines = before.lines;
  if (m_forcesEdges && wanted.edgeSamples == m_first.edgeSamples)
    wanted.edgeSamples = before.edgeSamples;
  if (settings == m_saved)
    return;
  m_saved = settings; // also if it fails, so it tries only once
  if (!m_file.empty() && !settings.Save(m_file))
    std::fprintf(stderr, "WARNING: The settings cannot be saved in %s\n", m_file.string().c_str());
}

void SettingsKeeper::WaitForNextFrame() {
  using Clock = std::chrono::steady_clock;
  if (graphics.mostFrames == 0)
    return;
  const auto length = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / graphics.mostFrames));
  m_nextFrame = std::max(m_nextFrame + length, Clock::now() - length); // after a slow frame, there is no hurry to catch up
  std::this_thread::sleep_until(m_nextFrame - std::chrono::milliseconds(2));
  while (Clock::now() < m_nextFrame)
    std::this_thread::yield();
}

void SettingsKeeper::FollowWindow() {
  if (!kHasWindow || !m_shown || !(*m_shown == graphics) || std::chrono::steady_clock::now() - m_windowChanged < std::chrono::seconds(2))
    return;
  const AuroraWindowSize size = aurora_get_window_size();
  graphics.isFullscreen = VIGetWindowFullscreen();
  if (!graphics.isFullscreen && size.width >= 320 && size.height >= 240) {
    graphics.windowWidth = static_cast<int>(size.width);
    graphics.windowHeight = static_cast<int>(size.height);
  }
  m_shown = graphics;
}

int SystemLanguage() {
  constexpr std::pair<std::string_view, int> kLanguages[] = {{"en", 2}, {"fr", 3}, {"de", 4}, {"es", 6}, {"it", 7}};
  int out = 2;
  if (SDL_Locale** const locales = SDL_GetPreferredLocales(nullptr)) {
    for (const auto& [name, number] : kLanguages)
      if (locales[0] && locales[0]->language && name == locales[0]->language)
        out = number;
    SDL_free(locales);
  }
  return out;
}

} // namespace vexxed

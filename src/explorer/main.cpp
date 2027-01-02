// Vexxplorer: browse the player's disc in place.
#include "settings.hpp"
#include "style.hpp"
#include "window.hpp"
#include "app/log_file.hpp"
#include "video/app_icon.hpp"
#include "video/draw_budget.hpp"

#include <SDL3/SDL.h>
#include <aurora/event.h>
#include <aurora/main.h>
#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include <cstdio>
#include <filesystem>
#include <memory>
#include <vector>

namespace {

std::filesystem::path SettingsPath() {
  char* folder = SDL_GetPrefPath("Vexxed", "Vexxplorer");
  if (!folder)
    return {};
  auto path = vexxed::explorer::Utf8Path(folder) / "explorer.txt";
  SDL_free(folder);
  return path;
}

// Beside the logs of the game, see vexxed::LogFolder.
std::filesystem::path LogFolder() {
  char* const game = SDL_GetPrefPath("Vexxed", "Vexxed");
  const auto path = game ? vexxed::explorer::Utf8Path(game) / "logs" : std::filesystem::path();
  SDL_free(game);
  return path;
}

// Until the first save, the settings from when the program was called Vexxed Explorer count.
std::filesystem::path SettingsToLoad(const std::filesystem::path& path) {
  std::error_code error;
  if (std::filesystem::exists(path, error))
    return path;
  return path.parent_path().parent_path() / "Vexxed Explorer" / path.filename();
}

void LogMessage(AuroraLogLevel level, const char* module, const char* message, unsigned int length) {
  if (level >= LOG_WARNING)
    std::fprintf(stderr, "%s: %.*s\n", module, static_cast<int>(length), message);
}

void Run(SDL_Window* window, const char* path, vexxed::explorer::ExplorerSettings settings,
         std::filesystem::path settingsPath) {
  using namespace vexxed::explorer;
  SDL_SetWindowMinimumSize(window, static_cast<int>(960 * Scale()), static_cast<int>(600 * Scale()));
  SDL_SetEventEnabled(SDL_EVENT_DROP_FILE, true);
  Window explorer(window, std::move(settings), std::move(settingsPath));
  if (path)
    explorer.Open(path);
  for (;;) {
    for (auto* event = aurora_update(); event && event->type != AURORA_NONE; ++event) {
      if (event->type == AURORA_EXIT) {
        int w = 0, h = 0;
        if (SDL_GetWindowSize(window, &w, &h))
          explorer.SaveWindowSize(w, h);
        return;
      }
      if (event->type == AURORA_SDL_EVENT && event->sdl.type == SDL_EVENT_DROP_FILE && event->sdl.drop.data)
        explorer.Drop(event->sdl.drop.data);
    }
    if (!aurora_begin_frame()) {
      SDL_Delay(10);
      continue;
    }
    vexxed::StartDrawBudget();
    explorer.Draw();
    aurora_end_frame();
  }
}

} // namespace

int main(int argc, char* argv[]) {
  const vexxed::LogFile log(LogFolder(), vexxed::kExplorerLog);
  const auto settingsPath = SettingsPath();
  auto settings = settingsPath.empty() ? vexxed::explorer::ExplorerSettings{}
                                       : vexxed::explorer::ExplorerSettings::Load(SettingsToLoad(settingsPath));
  AuroraConfig config{};
  config.appName = "Vexxplorer";
  config.windowWidth = static_cast<uint32_t>(settings.windowWidth);
  config.windowHeight = static_cast<uint32_t>(settings.windowHeight);
  config.windowPosX = config.windowPosY = -1;
  config.msaa = 4;
  config.vsync = true;
  config.imGuiInitCallback = vexxed::explorer::SetUpStyle;
  config.logCallback = LogMessage;
  config.logLevel = LOG_WARNING;
  const auto info = aurora_initialize(argc, argv, &config);
  if (info.window)
    vexxed::SetAppIcon(info.window);
  constexpr u32 kSize = 256 * 1024;
  std::vector<std::uint8_t> fifo(kSize + 32);
  void* start = fifo.data();
  auto space = fifo.size();
  GXInit(std::align(32, kSize, start, space), kSize);
  AuroraSetViewportPolicy(AURORA_VIEWPORT_STRETCH);
  Run(info.window, argc > 1 ? argv[1] : nullptr, std::move(settings), settingsPath);
  aurora_shutdown();
  return 0;
}

// Vexxed Level Editor: changes the levels of the player's own copy of the game, and makes mods of them.
#include "window.hpp"

#include "app/log_file.hpp"
#include "explorer/style.hpp"
#include "files/mods.hpp"
#include "video/app_icon.hpp"
#include "video/draw_budget.hpp"

#include <SDL3/SDL.h>
#include <aurora/event.h>
#include <aurora/imgui.h>
#include <aurora/main.h>
#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>

#include <cstdio>
#include <memory>
#include <vector>

namespace {

std::filesystem::path Folder() {
  char* const folder = SDL_GetPrefPath("Vexxed", "Vexxed Editor");
  const auto path = vexxed::TextToPath(folder ? folder : "");
  SDL_free(folder);
  return path;
}

// Beside the logs of the game, see vexxed::LogFolder.
std::filesystem::path LogFolder() {
  char* const game = SDL_GetPrefPath("Vexxed", "Vexxed");
  const auto path = game ? vexxed::TextToPath(game) / "logs" : std::filesystem::path();
  SDL_free(game);
  return path;
}

void LogMessage(AuroraLogLevel level, const char* module, const char* message, unsigned int length) {
  if (level >= LOG_WARNING)
    std::fprintf(stderr, "%s: %.*s\n", module, static_cast<int>(length), message);
}

void SetUpStyle(const AuroraWindowSize* size) {
  using namespace vexxed::explorer;
  vexxed::explorer::SetUpStyle(size);
  const float s = Scale();
  ImGuiStyle& style = ImGui::GetStyle();
  style.ItemSpacing = {6 * s, 6 * s};
  style.FramePadding = {9 * s, 6 * s};
  style.IndentSpacing = 14 * s;
  const auto color = [&](ImGuiCol key, ImU32 value) { style.Colors[key] = ImGui::ColorConvertU32ToFloat4(value); };
  color(ImGuiCol_PopupBg, Panel);
  color(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 150));
  color(ImGuiCol_Button, Raised);
  color(ImGuiCol_ButtonHovered, Line);
  color(ImGuiCol_ButtonActive, Selected);
  color(ImGuiCol_Header, Selected);
  color(ImGuiCol_HeaderActive, Selected);
  color(ImGuiCol_Tab, Panel);
  color(ImGuiCol_TabHovered, Line);
  color(ImGuiCol_TabSelected, Selected);
  color(ImGuiCol_CheckMark, Blue);
  color(ImGuiCol_TitleBgActive, Raised);
}

void Run(SDL_Window* window, const std::filesystem::path& folder, const char* path) {
  SDL_SetWindowMinimumSize(window, 1100, 640);
  SDL_SetEventEnabled(SDL_EVENT_DROP_FILE, true);
  vexxed::editor::Window editor(window, folder);
  if (path)
    editor.Open(path);
  while (!editor.IsDone()) {
    for (auto* event = aurora_update(); event && event->type != AURORA_NONE; ++event) {
      if (event->type == AURORA_EXIT)
        editor.AskToClose();
      if (event->type == AURORA_SDL_EVENT && event->sdl.type == SDL_EVENT_DROP_FILE && event->sdl.drop.data)
        editor.Open(event->sdl.drop.data);
      if (event->type == AURORA_SDL_EVENT)
        editor.TakeFingers(event->sdl);
    }
    if (!aurora_begin_frame()) {
      SDL_Delay(10);
      continue;
    }
    vexxed::StartDrawBudget();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    editor.Draw(size.x, size.y);
    aurora_end_frame();
  }
  int width = 0, height = 0;
  if (SDL_GetWindowSize(window, &width, &height))
    editor.SaveSettings(width, height);
}

} // namespace

int main(int argc, char* argv[]) {
  const vexxed::LogFile log(LogFolder(), vexxed::kEditorLog);
  const auto folder = Folder();
  const auto settings = vexxed::explorer::ExplorerSettings::Load(folder / "editor.txt");
  AuroraConfig config{};
  config.appName = "Vexxed Level Editor";
  config.windowWidth = static_cast<std::uint32_t>(settings.windowWidth);
  config.windowHeight = static_cast<std::uint32_t>(settings.windowHeight);
  config.windowPosX = config.windowPosY = -1;
  config.msaa = 4;
  config.vsync = true;
  config.imGuiInitCallback = SetUpStyle;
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
  Run(info.window, folder, argc > 1 ? argv[1] : nullptr);
  aurora_shutdown();
  return 0;
}

#include "app/disc_change.hpp"

#include "installer/installer.hpp"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_process.h>

#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

namespace vexxed {
namespace {
constexpr char kChange[] = "--change-disc";
bool isAsked = false;
} // namespace

bool FindGame(Options& options) {
  if (!options.disc.empty())
    return true;
  options.isInstalled = true;
  return installer::FindOrInstall(options.disc, options.changeDisc);
}

void AskForDiscChange() {
  isAsked = true;
  SDL_Event quit{};
  quit.type = SDL_EVENT_QUIT;
  SDL_PushEvent(&quit);
}

int RestartForDiscChange(int result, int argc, char* argv[]) {
  if (!isAsked || result != 0)
    return result;
  std::vector<const char*> arguments;
  for (int i = 0; i < argc; ++i)
    if (std::string_view(argv[i]) != kChange)
      arguments.push_back(argv[i]);
  arguments.push_back(kChange);
  arguments.push_back(nullptr);
  // In an AppImage the program lies in a folder that goes away with it, so it is the AppImage that starts again.
  if (const char* const image = std::getenv("APPIMAGE"); image && *image)
    arguments.front() = image;
  SDL_Process* const process = SDL_CreateProcess(arguments.data(), false);
  if (!process) {
    std::fprintf(stderr, "ERROR: Vexxed cannot start again: %s\n", SDL_GetError());
    return 1;
  }
  SDL_DestroyProcess(process); // it goes on
  return result;
}

} // namespace vexxed

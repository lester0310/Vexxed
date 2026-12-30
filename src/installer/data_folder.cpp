#include "data_folder.hpp"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_system.h>

#include <string_view>

namespace vexxed::installer {
namespace {
std::filesystem::path FromUtf8(std::string_view text) { return std::filesystem::path(std::u8string(text.begin(), text.end())); }
} // namespace

std::filesystem::path DataFolder() {
#if defined(__ANDROID__)
  if ((SDL_GetAndroidExternalStorageState() & SDL_ANDROID_EXTERNAL_STORAGE_WRITE) != 0)
    if (const char* const shared = SDL_GetAndroidExternalStoragePath()) // SDL keeps it
      return FromUtf8(shared);
#endif
  char* const folder = SDL_GetPrefPath("Vexxed", "Vexxed");
  const std::filesystem::path place = folder ? FromUtf8(folder) : std::filesystem::path();
  SDL_free(folder);
  return place;
}

} // namespace vexxed::installer

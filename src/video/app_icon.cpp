#include "app_icon.hpp"

#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_video.h>

#include <span>

namespace vexxed {

namespace installer {
std::span<const unsigned char> icon(); // made by embed.cmake
}

void SetAppIcon(SDL_Window* window) {
  const auto png = installer::icon();
  if (SDL_Surface* picture = SDL_LoadPNG_IO(SDL_IOFromConstMem(png.data(), png.size()), true)) {
    SDL_SetWindowIcon(window, picture);
    SDL_DestroySurface(picture);
  }
}

} // namespace vexxed

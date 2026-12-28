#include "style.hpp"
#include "video/app_icon.hpp"

#include <SDL3/SDL_surface.h>

#include <initializer_list>

namespace vexxed::explorer {
namespace {

ImTextureID LoadLogo() {
  SDL_Surface* loaded = LoadAppIcon();
  SDL_Surface* picture = loaded ? SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32) : nullptr;
  SDL_DestroySurface(loaded);
  // The texture has no smaller levels, so it gets close to its size on the screen in steps of one half.
  while (picture && picture->w > 128) {
    SDL_Surface* half = SDL_ScaleSurface(picture, picture->w / 2, picture->h / 2, SDL_SCALEMODE_LINEAR);
    SDL_DestroySurface(picture);
    picture = half;
  }
  ImTextureID texture{};
  if (picture && picture->pitch == picture->w * 4)
    texture = aurora_imgui_add_texture(static_cast<uint32_t>(picture->w), static_cast<uint32_t>(picture->h), picture->pixels);
  SDL_DestroySurface(picture);
  return texture;
}

} // namespace

void Logo(float x, float y, float size) {
  static const ImTextureID texture = LoadLogo();
  if (texture)
    ImGui::GetWindowDrawList()->AddImage(texture, Point(x, y), Point(x + size, y + size));
}

// Small line icons on a 20-unit grid. They scale with the text and need no icon font.
void Symbol(Icon icon, float x, float y, ImU32 color, float size) {
  auto* draw = ImGui::GetWindowDrawList();
  const float u = size / 20, stroke = 1.55f * u * Scale();
  const auto p = [&](float a, float b) { return Point(x + a * u, y + b * u); };
  const auto line = [&](std::initializer_list<ImVec2> points) {
    draw->AddPolyline(points.begin(), static_cast<int>(points.size()), color, 0, stroke);
  };
  const auto circle = [&](float a, float b, float radius) {
    draw->AddCircle(p(a, b), radius * u * Scale(), color, 24, stroke);
  };
  const auto rect = [&](int a, int b, int c, int d) { draw->AddRect(p(a,b), p(c,d), color, u * Scale(), 0, stroke); };
  switch (icon) {
  case Icon::Disc:
    circle(10,10,8); circle(10,10,2); line({p(5,9),p(6,7),p(8,5)}); break;
  case Icon::Folder:
    line({p(2,16),p(2,4),p(8,4),p(10,6),p(18,6),p(18,16),p(2,16)}); break;
  case Icon::Search:
    circle(8,8,6); line({p(12,12),p(18,18)}); break;
  case Icon::Grid:
    rect(2,2,8,8); rect(12,2,18,8); rect(2,12,8,18); rect(12,12,18,18); break;
  case Icon::User:
    circle(10,6,3.5f); line({p(3,18),p(4,14),p(7,12),p(13,12),p(16,14),p(17,18)}); break;
  case Icon::People:
    circle(7,6,3); line({p(1,17),p(2,14),p(5,12),p(9,12),p(12,14),p(13,17)});
    line({p(12,3),p(15,4),p(16,6),p(15,9),p(13,10)}); line({p(14,12),p(17,13),p(19,17)}); break;
  case Icon::Enemy:
    line({p(6,18),p(6,15),p(2,12),p(2,8),p(4,4),p(8,2),p(12,2),p(16,4),p(18,8),p(18,12),p(14,15),p(14,18),p(6,18)});
    circle(7,10,1.3f); circle(13,10,1.3f); line({p(10,15),p(10,18)}); break;
  case Icon::Crown:
    line({p(4,14),p(2,5),p(7,9),p(10,3),p(13,9),p(18,5),p(16,14),p(4,14)}); line({p(4,17),p(16,17)}); break;
  case Icon::Film:
    rect(2,3,18,17); line({p(6,3),p(6,17)}); line({p(14,3),p(14,17)}); line({p(2,10),p(18,10)}); break;
  case Icon::Cube:
    line({p(10,1),p(18,5.5f),p(18,14.5f),p(10,19),p(2,14.5f),p(2,5.5f),p(10,1)});
    line({p(2,5.5f),p(10,10),p(18,5.5f)}); line({p(10,10),p(10,19)}); break;
  case Icon::Globe:
    circle(10,10,8); line({p(2,10),p(18,10)});
    line({p(10,2),p(7,6),p(7,14),p(10,18),p(13,14),p(13,6),p(10,2)}); break;
  case Icon::Layers:
    line({p(1,6),p(10,2),p(19,6),p(10,10),p(1,6)});
    for (int i : {10,14})
      line({p(1,i),p(10,i+4),p(19,i)});
    break;
  case Icon::Boxes:
    rect(7,2,13,8); rect(2,11,8,17); rect(12,11,18,17); break;
  case Icon::Bone:
    line({p(3,13),p(6,12),p(12,6),p(12,3),p(14,2),p(16,3),p(16,5),p(18,5),p(19,7),p(18,9),
          p(15,9),p(9,15),p(8,18),p(6,19),p(4,18),p(4,16),p(2,16),p(1,14),p(3,13)}); break;
  case Icon::Picture:
    rect(2,3,18,17); circle(7,8,1.5f); line({p(4,17),p(12,9),p(18,15)}); break;
  case Icon::Clip:
  case Icon::Play:
    line({p(5,3),p(16,10),p(5,17),p(5,3)}); break;
  case Icon::Pause:
    line({p(6,4),p(6,16)}); line({p(14,4),p(14,16)}); break;
  case Icon::Stop:
    rect(5,5,15,15); break;
  case Icon::Loop:
    line({p(4,9),p(4,6),p(7,4),p(14,4),p(16,6)}); line({p(13,2),p(16,6),p(12,7)});
    line({p(16,11),p(16,14),p(13,16),p(6,16),p(4,14)}); line({p(7,18),p(4,14),p(8,13)}); break;
  case Icon::Export:
    line({p(10,13),p(10,3)}); line({p(6,7),p(10,3),p(14,7)});
    line({p(3,12),p(3,17),p(17,17),p(17,12)}); break;
  case Icon::Import:
    line({p(10,3),p(10,13)}); line({p(6,9),p(10,13),p(14,9)});
    line({p(3,12),p(3,17),p(17,17),p(17,12)}); break;
  case Icon::Check:
    circle(10,10,8); line({p(6,10),p(9,13),p(14,7)}); break;
  case Icon::Warning:
    line({p(1,17),p(10,2),p(19,17),p(1,17)}); line({p(10,7),p(10,12)}); line({p(10,13),p(10,15)}); break;
  case Icon::Right: line({p(7,4),p(13,10),p(7,16)}); break;
  case Icon::Down: line({p(4,7),p(10,13),p(16,7)}); break;
  case Icon::Close: line({p(4,4),p(16,16)}); line({p(4,16),p(16,4)}); break;
  case Icon::Copy: rect(7,7,17,18); line({p(4,13),p(2,13),p(2,2),p(12,2),p(12,4)}); break;
  case Icon::None: break;
  }
}

} // namespace vexxed::explorer

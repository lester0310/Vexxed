#include "menu/loading_screen.hpp"

#include "menu/sharp_words.hpp"
#include "video/picture.hpp"
#include "video/text.hpp"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

namespace vexxed {

std::unique_ptr<LoadingScreen> LoadingScreen::Read(GameFiles& files, std::string& error) {
  auto screen = std::unique_ptr<LoadingScreen>(new LoadingScreen);
  const auto read = [&](const std::string& name, Texture& out) {
    const auto data = files.Read(name, error);
    auto texture = data ? Texture::Parse(*data, error) : std::nullopt;
    if (texture)
      out = std::move(*texture);
    return texture.has_value();
  };
  const std::string folder = "data\\textures\\onscreengraphics\\loadingscreen\\";
  if (!read(folder + "loadtimer_light_nm.tgax", screen->m_dot) || !read(folder + "loadtimer_w-alpha_nm.tgax", screen->m_ring))
    return nullptr;
  const auto data = files.Read("data\\fonts\\jinx24font.fnt", error);
  auto font = data ? Font::Parse(*data, error) : std::nullopt;
  if (!font || !read(font->textureName, screen->m_letters))
    return nullptr;
  screen->m_letters = SharpWords::SharpenLetters(screen->m_letters);
  screen->m_font = std::move(*font);
  return screen;
}

static std::string_view LoadingText(int language) {
  switch (language) {
  case 3:
    return "Chargement";
  case 4:
    return "Das Spiel wird geladen";
  case 6:
    return "Cargando";
  case 7:
    return "Caricamento in corso";
  default:
    return "Loading";
  }
}

// CLoadingScreen::Render
void LoadingScreen::Draw(int language) {
  constexpr std::array<std::pair<float, float>, 8> kPlaces = {
      {{0.492f, 0.45f}, {0.53f, 0.503f}, {0.53f, 0.578f}, {0.492f, 0.63f}, {0.439f, 0.63f}, {0.4f, 0.578f}, {0.4f, 0.503f}, {0.439f, 0.45f}}};
  constexpr float kDotSize = 1.3f, kTextSize = 1.3f;
  SetUpFlatDrawing();
  ++m_frame;
  const auto draw = [](const Texture& picture, std::pair<float, float> place, float size, float opacity) {
    const float x = place.first * kScreenWidth, y = place.second * kScreenHeight;
    DrawPicture(picture, {x, y, x + static_cast<float>(picture.width) * size, y + static_cast<float>(picture.height) * size}, {0, 0, 1, 1}, opacity);
  };
  for (int i = 0; i < 8; ++i)
    draw(m_dot, kPlaces[static_cast<std::size_t>(std::max(m_frame + i, 0) % 8)], kDotSize, static_cast<float>(i + 1) / 9);
  draw(m_ring, {0.4f, 0.45f}, 1, 1);
  const std::string_view text = LoadingText(language);
  PrintText(m_font, m_letters, text, (kScreenWidth - m_font.Width(text) * kTextSize) / 2, kScreenHeight * 0.75f, {kTextSize, {255, 255, 0, 255}, {255, 0, 0, 255}});
}

} // namespace vexxed

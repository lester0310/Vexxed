#include "hud.hpp"

#include "video/picture.hpp"
#include "video/text.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

std::unique_ptr<Hud> Hud::Load(GameFiles& files, std::string& error) {
  constexpr const char* kPictures[] = {"pickupheart", "redjar_nm", "redshard_nm", "healthmeter\\hpmeter_nm", "healthmeter\\hpmeter_gem_nm", "bubble-timer"};
  auto hud = std::unique_ptr<Hud>(new Hud);
  const auto read = [&](const std::string& name, Texture& out) {
    const auto data = files.Read(name, error);
    auto texture = data ? Texture::Parse(*data, error) : std::nullopt;
    if (texture)
      out = std::move(*texture);
    return texture.has_value();
  };
  for (std::size_t i = 0; i < hud->m_pictures.size(); ++i)
    if (!read(std::string("data\\textures\\onscreengraphics\\") + kPictures[i] + ".tgax", hud->m_pictures[i]))
      return nullptr;
  const auto data = files.Read("data\\fonts\\jinx24font.fnt", error);
  auto font = data ? Font::Parse(*data, error) : std::nullopt;
  if (!font || !read(font->textureName, hud->m_letters))
    return nullptr;
  hud->m_font = std::move(*font);
  return hud;
}

void Hud::Draw() const {
  // Everything is at the left. In a wide window it stays at the edge, and does not move to the middle.
  const float side = SideWidth();
  for (const HudItem& item : m_items.Get()) {
    if (item.opacity <= 0)
      continue;
    if (item.kind == HudItem::Kind::Number) {
      DrawNumber(item, side);
      continue;
    }
    const Texture& picture = m_pictures[static_cast<std::size_t>(item.kind)];
    const float x = item.x * kScreenWidth - side, y = item.y * kScreenHeight;
    const float width = static_cast<float>(picture.width) * item.width / 2, height = static_cast<float>(picture.height) * item.height / 2;
    DrawPicture(picture, {x - width, y - height, x + width, y + height}, {0, 0, 1, 1}, item.opacity, item.color);
  }
}

// All digits are equally far from each other, and white with a shadow.
void Hud::DrawNumber(const HudItem& item, float side) const {
  const std::string text = std::to_string(item.number);
  const auto opacity = static_cast<std::uint8_t>(std::clamp(item.opacity, 0.0f, 1.0f) * 255);
  const auto byte = [](float part) { return static_cast<std::uint8_t>(std::lround(part * 255)); };
  const float step = m_font.Get('3').width * item.width * 0.7f;
  const float left = item.x * kScreenWidth - side - static_cast<float>(text.size()) * step / 2, top = item.y * kScreenHeight;
  for (const bool isShadow : {true, false}) {
    TextStyle style{item.width, {255, 255, 255, opacity}, {byte(item.color[0]), byte(item.color[1]), byte(item.color[2]), opacity}, item.height};
    if (isShadow)
      style.upper = style.lower = {0, 0, 0, opacity};
    for (std::size_t i = text.size(); i > 0; --i)
      PrintText(m_font, m_letters, text.substr(i - 1, 1), left + static_cast<float>(i - 1) * step + (isShadow ? 2 * item.width : 0),
                top + (isShadow ? 2 * item.height : 0), style);
  }
}

} // namespace vexxed

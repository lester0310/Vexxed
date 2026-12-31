#include "hud.hpp"

#include "menu/sharp_words.hpp"
#include "video/picture.hpp"
#include "video/text.hpp"

#include <algorithm>
#include <cmath>

namespace vexxed {

std::unique_ptr<Hud> Hud::Load(GameFiles& files, std::string& error) {
  constexpr const char* kPictures[] = {"pickupheart", "redjar_nm", "redshard_nm", "healthmeter\\hpmeter_nm", "healthmeter\\hpmeter_gem_nm", "bubble-timer",
                                       "powerbar_nm", "powerfill_nm"};
  auto hud = std::unique_ptr<Hud>(new Hud);
  const auto read = [&](const std::string& name, Texture& out) {
    const auto data = files.Read(name, error);
    auto texture = data ? Texture::Parse(*data, error) : std::nullopt;
    if (texture)
      out = std::move(*texture);
    return texture.has_value();
  };
  for (std::size_t i = 0; i < hud->m_pictures.size(); ++i) {
    const auto name = std::string("data\\textures\\onscreengraphics\\") + kPictures[i] + ".tgax";
    // Keep the health meter even though the November prototype lacks the later HUD artwork.
    const auto kind = static_cast<HudItem::Kind>(i);
    if (files.Main().IsPs2Prototype() && (kind == HudItem::Kind::Air || kind == HudItem::Kind::Power) && !files.Has(name))
      continue;
    if (!read(name, hud->m_pictures[i]))
      return nullptr;
  }
  const auto data = files.Read("data\\fonts\\jinx24font.fnt", error);
  auto font = data ? Font::Parse(*data, error) : std::nullopt;
  if (!font || !read(font->textureName, hud->m_letters))
    return nullptr;
  hud->m_letters = SharpWords::SharpenLetters(hud->m_letters);
  hud->m_font = std::move(*font);
  if (Texture picture; read("data\\textures\\onscreengraphics\\timerback.tgax", picture))
    hud->m_behindTime = std::move(picture);
  return hud;
}

void Hud::Draw() const {
  // In a wide window all stays at the edges, the power at the right and the rest at the left, and does not move to the middle.
  const float side = SideWidth();
  for (const HudItem& item : m_items.Get()) {
    if (item.opacity <= 0)
      continue;
    if (item.kind == HudItem::Kind::Number) {
      DrawNumber(item, side);
      continue;
    }
    const Texture& picture = m_pictures[static_cast<std::size_t>(item.kind)];
    if (!picture.width)
      continue;
    const bool isPower = item.kind == HudItem::Kind::Power, isAtRight = isPower || item.kind == HudItem::Kind::PowerBar || item.isAtRight;
    const float x = item.x * kScreenWidth + (isAtRight ? side : -side), y = item.y * kScreenHeight;
    const float width = static_cast<float>(picture.width) * item.width / 2, height = static_cast<float>(picture.height) * item.height / 2;
    DrawPicture(picture, {x - (isPower ? 2 * width : width), y - height, isPower ? x : x + width, y + height}, {0, 0, 1, 1}, item.opacity, item.color);
  }
}

// CCountdownDisplay::RenderSprite and RenderText. At the right; all digits are equally far from each other, and nearer to a point.
void Hud::Draw(const std::vector<Countdown>& countdowns) const {
  const float side = SideWidth();
  const float lift = m_hasTouchButtons ? 0.5f : 0; // above the buttons for fingers, below the meter of his health
  for (const Countdown& one : countdowns) {
    if (m_behindTime) {
      constexpr float kOutside = 0.02f, kPi = 3.14159265f;
      const float kBottom = 0.92f - lift;
      const float width = static_cast<float>(m_behindTime->width) * 1.25f, height = static_cast<float>(m_behindTime->height) * 1.2f;
      const float shown = kScreenWidth + side - width, hidden = kScreenWidth * (1 + kOutside) + side + width;
      const float x = hidden + (shown - hidden) * (1 - std::cos(one.slide * kPi)) / 2, y = kScreenHeight * kBottom - height;
      if (one.slide > 0)
        DrawPicture(*m_behindTime, {x, y, x + width, y + height}, {0, 0, 1, 1}, 1, {1, 1, 1});
    }
    if (one.opacity <= 0)
      continue;
    const auto opacity = static_cast<std::uint8_t>(std::clamp(one.opacity, 0.0f, 1.0f) * 255);
    const float width = 1.8f * one.size, height = 2.2f * one.size;
    const float digit = m_font.Get('3').width * width * 0.7f, point = m_font.Get('.').width * width;
    const float right = kScreenWidth * 0.9f + side, top = kScreenHeight * (0.9f - lift) - m_font.LineHeight() * height;
    const std::string text = one.Text();
    for (const bool isShadow : {true, false}) {
      TextStyle style{width, {255, 255, 255, opacity}, {255, 255, 255, opacity}, height};
      if (isShadow)
        style.upper = style.lower = {0, 0, 0, opacity};
      float x = right;
      for (std::size_t i = text.size(); i > 0; --i) {
        const char c = text[i - 1];
        x -= c == ':' ? point * 0.7f : c == '.' ? point * 0.5f : digit;
        PrintText(m_font, m_letters, text.substr(i - 1, 1), x + (isShadow ? 2 * width : 0), top + (isShadow ? 2 * height : 0), style);
        x -= c == ':' ? point * 0.35f : c == '.' ? point * 0.1f : 0;
      }
    }
  }
}

void Hud::Draw(const std::vector<Label>& labels) const {
  for (const Label& one : labels) {
    const std::string text = std::to_string(one.number);
    float width = 0;
    for (const char c : text)
      width += m_font.Get(static_cast<unsigned char>(c)).width;
    const float x = one.x - width / 2, y = one.y - m_font.LineHeight() / 2;
    PrintText(m_font, m_letters, text, x + 2, y + 2, {1, {0, 0, 0, 255}, {0, 0, 0, 255}, 1});
    PrintText(m_font, m_letters, text, x, y, {1, {255, 255, 255, 255}, {255, 255, 255, 255}, 1});
  }
}

void Hud::Draw(const std::vector<ScreenText>& texts) const {
  for (const ScreenText& one : texts) {
    float width = 0;
    for (const char c : one.text)
      width += m_font.Get(static_cast<unsigned char>(c)).width * one.size;
    const float x = one.x * kScreenWidth - width * one.partLeft, y = one.y * kScreenHeight - m_font.LineHeight() * one.size * one.partUp;
    PrintText(m_font, m_letters, one.text, x + 2 * one.size, y + 2 * one.size, {one.size, {0, 0, 0, 255}, {0, 0, 0, 255}, one.size});
    PrintText(m_font, m_letters, one.text, x, y, {one.size, {255, 255, 255, 255}, {255, 255, 255, 255}, one.size});
  }
}

// All digits are equally far from each other, and white with a shadow.
void Hud::DrawNumber(const HudItem& item, float side) const {
  const std::string text = (item.hasPlus ? "+" : "") + std::to_string(item.number);
  const auto opacity = static_cast<std::uint8_t>(std::clamp(item.opacity, 0.0f, 1.0f) * 255);
  const auto byte = [](float part) { return static_cast<std::uint8_t>(std::lround(part * 255)); };
  const float step = m_font.Get('3').width * item.width * 0.7f;
  const auto length = static_cast<float>(text.size());
  const float left = item.x * kScreenWidth + (item.isPower ? side - (length - 1) * step : (item.isAtRight ? side : -side) - length * step / 2), top = item.y * kScreenHeight;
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

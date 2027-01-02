#include "menu/update_notice.hpp"

#include "menu/action_buttons.hpp"
#include "menu/help_page.hpp"
#include "menu/sharp_words.hpp"
#include "video/picture.hpp"
#include "video/text.hpp"

#include <algorithm>
#include <string_view>
#include <utility>

namespace vexxed {

std::unique_ptr<UpdateNotice> UpdateNotice::Load(GameFiles& files) {
  std::string error;
  const auto fontFile = files.Read("data\\fonts\\jinx24font.fnt", error);
  auto font = fontFile ? Font::Parse(*fontFile, error) : std::nullopt;
  const auto lettersFile = font ? files.Read(font->textureName, error) : std::nullopt;
  const auto letters = lettersFile ? Texture::Parse(*lettersFile, error) : std::nullopt;
  if (!letters)
    return nullptr;
  auto out = std::make_unique<UpdateNotice>();
  out->m_font = std::move(*font);
  out->m_letters = SharpWords::SharpenLetters(*letters);
  if (const auto button = files.Read("data\\textures\\frontend\\controls\\osg_bf_y.tgax", error))
    out->m_y = Texture::Parse(*button, error);
  return out;
}

void UpdateNotice::Draw(const std::string& version, int language) {
  const float size = tapsMenus ? 1.35f : 1; // for a fingertip
  const float first = 17 * size, second = 14 * size, button = 18, pad = 10 * size;
  const auto width = [&](std::string_view text, float height) { return m_font.Width(text) * height / m_font.LineHeight(); };
  const auto print = [&](std::string_view text, float x, float y, float height, const Color& color) {
    constexpr Color kShadow{0, 0, 0, 220};
    const float scale = height / m_font.LineHeight();
    PrintText(m_font, m_letters, text, x + 1, y + 1, {scale, kShadow, kShadow});
    PrintText(m_font, m_letters, text, x, y, {scale, color, color});
  };
  const std::string news = NewVersionText(version, language), what = OpenDownloadsText(language);
  const float before = !tapsMenus && m_y ? button + 6 : 0; // room for the picture of the button
  m_right = 618;
  m_left = m_right - std::max(width(news, first), before + width(what, second)) - 2 * pad;
  m_top = 20;
  m_bottom = m_top + 52 * size;
  SetUpFlatDrawing();
  UseWholeScreen();
  DrawBox({0, 0, 0}, 0.7f, {m_left, m_top, m_right, m_bottom});
  DrawBox({0.35f, 0.7f, 1}, 0.9f, {m_left, m_top, m_left + 2, m_bottom});
  print(news, m_left + pad, m_top + 6 * size, first, {255, 255, 255, 255});
  if (before > 0)
    DrawPicture(*m_y, {m_left + pad, m_top + 27, m_left + pad + button, m_top + 27 + button});
  print(what, m_left + pad + before, m_top + 29 * size, second, {170, 210, 255, 255});
}

bool UpdateNotice::IsOn(const MenuFinger& finger) const {
  return finger.startX >= m_left && finger.startX <= m_right && finger.startY >= m_top && finger.startY <= m_bottom;
}

} // namespace vexxed

#include "graphics_screen.hpp"

#include "video/picture.hpp"
#include "video/text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace vexxed {
namespace {

constexpr int kMoveSound = 5584, kChangeSound = 5676, kCloseSound = 3244; // those of the options menu
constexpr char kTexts[] = "data\\text\\frontend.txm";
constexpr int kSelectText = 1, kBackText = 3;

constexpr Color kBright{255, 255, 255, 255}, kBrightLower{150, 215, 255, 255};
constexpr Color kUsual{150, 185, 215, 255}, kUsualLower{80, 120, 165, 255};
constexpr Color kUnused{90, 95, 105, 255}, kNote{255, 190, 90, 255};

} // namespace

std::unique_ptr<GraphicsScreen> GraphicsScreen::Load(GameFiles& files, SoundPlayer* sounds, SharpWords& words, GraphicsPage page, int language) {
  std::string error;
  const auto picture = [&](const std::string& name) {
    const auto file = files.Read(name + "x", error); // .tga became .tgax on the disc
    return file ? Texture::Parse(*file, error) : std::nullopt;
  };
  const auto fontFile = files.Read("data\\fonts\\jinx24font.fnt", error);
  auto font = fontFile ? Font::Parse(*fontFile, error) : std::nullopt;
  const auto lettersFile = font ? files.Read(font->textureName, error) : std::nullopt;
  auto letters = lettersFile ? Texture::Parse(*lettersFile, error) : std::nullopt;
  if (!letters) {
    std::fprintf(stderr, "WARNING: The graphics settings cannot be shown: %s\n", error.c_str());
    return nullptr;
  }
  std::unique_ptr<GraphicsScreen> screen(new GraphicsScreen(std::move(page), language));
  screen->m_font = std::move(*font);
  screen->m_letters = SharpWords::SharpenLetters(*letters);
  if (Texture title = words.Sharpen(TranslatedName("port\\graphics-light.tga", language), {}, picture); title.width != 0)
    screen->m_title = std::move(title);
  screen->m_accept = picture("data\\textures\\frontend\\controls\\osg_bf_a.tga");
  screen->m_back = picture("data\\textures\\frontend\\controls\\osg_bf_bbutton.tga");
  for (const std::string& name : {TranslatedName(kTexts, language), std::string(kTexts)}) // the first text of a number counts
    if (const auto file = files.Read(name, error))
      if (const auto texts = ParseTexts(*file, error))
        screen->m_texts.insert(texts->begin(), texts->end());
  if (sounds) {
    screen->m_sounds = sounds;
    for (const int number : {kMoveSound, kChangeSound, kCloseSound})
      sounds->Load(number);
  }
  return screen;
}

bool GraphicsScreen::Update(float seconds, const LevelLinks::Buttons& buttons) {
  m_shown += seconds;
  const GraphicsPage::Happened happened = m_page.Update(seconds, buttons);
  if (m_sounds && (happened.moved || happened.changed || happened.closed))
    m_sounds->Play(happened.closed ? kCloseSound : happened.changed ? kChangeSound : kMoveSound);
  return !happened.closed;
}

void GraphicsScreen::Draw(float) {
  constexpr float kLeft = 78, kRight = 562, kValue = 452, kArrow = 92; // of the values: their middle, and how far from it the arrows are
  constexpr float kTop = 72, kBottom = 404, kHints = 455;
  const float appears = std::min(m_shown / 0.15f, 1.0f);
  const auto print = [&](std::string_view text, float x, float y, float height, Color upper, Color lower) {
    upper.alpha = lower.alpha = static_cast<std::uint8_t>(255 * appears);
    const float scale = height / m_font.LineHeight();
    const Color shadow{0, 0, 0, static_cast<std::uint8_t>(200 * appears)};
    PrintText(m_font, m_letters, text, x + 1, y + 1, {scale, shadow, shadow});
    PrintText(m_font, m_letters, text, x, y, {scale, upper, lower});
  };
  const auto width = [&](std::string_view text, float height) { return m_font.Width(text) * height / m_font.LineHeight(); };

  DrawColor({0, 0, 0}, 0.55f * appears);
  DrawBox({0, 0, 0}, 0.35f * appears, {kLeft - 10, kTop, kRight + 10, kBottom});
  if (m_title)
    DrawPicture(*m_title, {220, 14, 420, 64}, {0, 0, 1, 1}, appears);
  else
    print(PageTitle(m_language), 320 - width(PageTitle(m_language), 32) / 2, 22, 32, kBright, kBrightLower);

  const auto& rows = m_page.Rows();
  const float step = (kBottom - kTop) / static_cast<float>(rows.size()), height = step * 0.92f;
  float y = kTop;
  for (const GraphicsRow row : rows) {
    const bool hasFocus = row == m_page.Focus(), isUsed = m_page.IsUsed(row);
    if (hasFocus)
      DrawBox({0.25f, 0.55f, 0.95f}, (0.3f + 0.08f * std::sin(m_shown * 5)) * appears, {kLeft - 10, y, kRight + 10, y + step});
    const Color& upper = !isUsed ? kUnused : hasFocus ? kBright : kUsual;
    const Color& lower = !isUsed ? kUnused : hasFocus ? kBrightLower : kUsualLower;
    const float textY = y + (step - height) / 2;
    print(NameOf(row, m_language), kLeft, textY, height, upper, lower);
    const std::string value = m_page.ValueOf(row, m_language);
    const bool isNote = m_page.NeedsNewStart(row);
    print(value, kValue - width(value, height) / 2, textY, height, isNote ? kNote : upper, isNote ? kNote : lower);
    if (hasFocus && m_page.CanStep(row, -1))
      print("<", kValue - kArrow - width("<", height) / 2, textY, height, upper, lower);
    if (hasFocus && m_page.CanStep(row, 1))
      print(">", kValue + kArrow - width(">", height) / 2, textY, height, upper, lower);
    y += step;
  }

  constexpr float kSmall = 15;
  const bool hasNote = m_page.NeedsNewStart(m_page.Focus());
  const std::string explanation = hasNote ? NewStartNote(m_language) : ExplanationOf(m_page.Focus(), m_language);
  const std::string wrapped = m_font.Wrap(explanation, 560 * m_font.LineHeight() / kSmall);
  float lineY = kBottom + 9;
  for (std::string_view rest = wrapped; !rest.empty(); lineY += kSmall) {
    const std::string_view line = rest.substr(0, rest.find('\n'));
    print(line, 320 - width(line, kSmall) / 2, lineY, kSmall, hasNote ? kNote : kUsual, hasNote ? kNote : kUsual);
    rest.remove_prefix(std::min(line.size() + 1, rest.size()));
  }

  constexpr float kButton = 20;
  const auto text = [&](int number) {
    const auto found = m_texts.find(number);
    return found == m_texts.end() ? std::string() : found->second;
  };
  if (m_accept)
    DrawPicture(*m_accept, {kLeft - 10, kHints, kLeft - 10 + kButton, kHints + kButton}, {0, 0, 1, 1}, appears);
  print(text(kSelectText), kLeft + 16, kHints + 1, 17, kUsual, kUsualLower);
  if (m_back)
    DrawPicture(*m_back, {kRight + 10 - kButton, kHints, kRight + 10, kHints + kButton}, {0, 0, 1, 1}, appears);
  print(text(kBackText), kRight - 16 - width(text(kBackText), 17), kHints + 1, 17, kUsual, kUsualLower);
}

} // namespace vexxed

#include "enhancements_page.hpp"

#include "video/picture.hpp"
#include "video/text.hpp"

namespace vexxed {
namespace {

constexpr int kMoveSound = 5584, kChangeSound = 5581, kBackSound = 3244; // those of the options

} // namespace

std::unique_ptr<EnhancementsPage> EnhancementsPage::Load(GameFiles& files, SoundPlayer* sounds, int language, std::string& error) {
  const auto file = files.Read("data\\fonts\\jinx24font.fnt", error);
  auto font = file ? Font::Parse(*file, error) : std::nullopt;
  const auto read = [&](const std::string& name) {
    const auto picture = files.Read(name, error);
    return picture ? Texture::Parse(*picture, error) : std::nullopt;
  };
  auto letters = font ? read(font->textureName) : std::nullopt;
  auto button = letters ? read("data\\textures\\frontend\\controls\\osg_bf_bbutton.tgax") : std::nullopt;
  if (!button)
    return nullptr;
  if (sounds)
    for (const int number : {kMoveSound, kChangeSound, kBackSound})
      sounds->Load(number);
  return std::unique_ptr<EnhancementsPage>(new EnhancementsPage(std::move(*font), std::move(*letters), std::move(*button), sounds, language));
}

bool EnhancementsPage::Update(std::uint32_t pressed, Settings& settings) {
  const Enhancements::Answer answer = m_page.Press(pressed, settings);
  if (m_sounds && answer != Enhancements::Answer::Nothing)
    m_sounds->Play(answer == Enhancements::Answer::Moved ? kMoveSound : answer == Enhancements::Answer::Changed ? kChangeSound : kBackSound);
  return answer != Enhancements::Answer::Closed;
}

void EnhancementsPage::Draw(const Settings& settings) const {
  constexpr float kLeft = 60, kRight = 580, kTop = 60, kFirstRow = 150, kStep = 50;
  constexpr Color kPale{200, 232, 255, 255}, kBlue{48, 136, 208, 255}, kWhite{255, 255, 255, 255}, kGray{150, 160, 175, 255}, kShade{0, 12, 40, 255};
  DrawBox({0, 0.02f, 0.08f}, 0.7f, {kLeft - 24, kTop - 24, kRight + 24, 436});
  const auto print = [&](const std::string& text, float x, float y, float size, const Color& upper, const Color& lower) {
    PrintText(m_font, m_letters, text, x + 2, y + 2, {size, kShade, kShade});
    PrintText(m_font, m_letters, text, x, y, {size, upper, lower});
  };
  print(m_page.Texts().title, kLeft, kTop, 1.3f, kPale, kBlue);
  const auto rows = m_page.Rows(settings);
  for (std::size_t i = 0; i < rows.size(); ++i) {
    const bool isChosen = i == m_page.Chosen();
    const float y = kFirstRow + static_cast<float>(i) * kStep, size = 0.9f;
    const Color& upper = isChosen ? kWhite : kGray;
    const Color& lower = isChosen ? kPale : kGray;
    const std::string value = isChosen ? "< " + rows[i].values[rows[i].now] + " >" : rows[i].values[rows[i].now];
    print(rows[i].name, kLeft, y, size, upper, lower);
    print(value, kRight - m_font.Width(value) * size, y, size, upper, lower);
  }
  constexpr float kButton = 22, kSmall = 0.7f;
  const std::string& back = m_page.Texts().back;
  const float y = 396;
  DrawPicture(m_button, {kRight - kButton, y, kRight, y + kButton});
  print(back, kRight - kButton - 8 - m_font.Width(back) * kSmall, y, kSmall, kPale, kBlue);
}

} // namespace vexxed

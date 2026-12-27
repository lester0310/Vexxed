#include "enhancements.hpp"

#include "video/flying_camera.hpp"

namespace vexxed {

const EnhancementTexts& TextsOfEnhancements(int language) {
  // The special letters have the numbers that game_text.cpp gives them.
  static const EnhancementTexts kEnglish{"Enhancements", "Picture", "4:3", "Wide 16:9", "Full screen", "On", "Off", "back"};
  static const EnhancementTexts kFrench{"Am\x82liorations", "Image", "4:3", "Large 16:9", "Plein \x82" "cran", "Oui", "Non", "retour"};
  static const EnhancementTexts kGerman{"Verbesserungen", "Bild", "4:3", "Breit 16:9", "Vollbild", "An", "Aus", "zur\x81" "ck"};
  static const EnhancementTexts kSpanish{"Mejoras", "Imagen", "4:3", "Ancha 16:9", "Pantalla completa", "S\xA1", "No", "volver"};
  static const EnhancementTexts kItalian{"Miglioramenti", "Immagine", "4:3", "Larga 16:9", "Schermo intero", "S\x8D", "No", "indietro"};
  switch (language) { // see LevelLinks::Language
    case 3:
      return kFrench;
    case 4:
      return kGerman;
    case 6:
      return kSpanish;
    case 7:
      return kItalian;
    default:
      return kEnglish;
  }
}

std::vector<Enhancements::Row> Enhancements::Rows(const Settings& settings) const {
  return {
      {m_texts.picture, {m_texts.narrow, m_texts.wide}, settings.isWide},
      {m_texts.fullScreen, {m_texts.off, m_texts.on}, settings.isFullScreen},
  };
}

Enhancements::Answer Enhancements::Press(std::uint32_t pressed, Settings& settings) {
  using namespace MenuButton;
  constexpr std::size_t kRows = 2;
  if ((pressed & (kB | kBack)) != 0)
    return Answer::Closed;
  if ((pressed & (kUp | kStickUp | kDown | kStickDown)) != 0) {
    const bool isDown = (pressed & (kDown | kStickDown)) != 0;
    m_chosen = (m_chosen + (isDown ? 1 : kRows - 1)) % kRows;
    return Answer::Moved;
  }
  if ((pressed & (kA | kStart | kLeft | kStickLeft | kRight | kStickRight)) == 0)
    return Answer::Nothing;
  bool& value = m_chosen == 0 ? settings.isWide : settings.isFullScreen; // both have two values, so left and right do the same
  value = !value;
  return Answer::Changed;
}

} // namespace vexxed

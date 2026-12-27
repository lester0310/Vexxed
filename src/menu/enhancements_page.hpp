// Draws the page of enhancements.hpp, and gives it sounds.
#pragma once

#include "audio/sound_player.hpp"
#include "files/font.hpp"
#include "files/game_files.hpp"
#include "files/texture.hpp"
#include "menu/enhancements.hpp"

#include <memory>
#include <string>

namespace vexxed {

class EnhancementsPage {
public:
  // `sounds`: null if it is silent
  static std::unique_ptr<EnhancementsPage> Load(GameFiles& files, SoundPlayer* sounds, int language, std::string& error);

  // Returns false once it closes.
  bool Update(std::uint32_t pressed, Settings& settings);
  void Draw(const Settings& settings) const;

private:
  EnhancementsPage(Font font, Texture letters, Texture button, SoundPlayer* sounds, int language)
      : m_page(language), m_font(std::move(font)), m_letters(std::move(letters)), m_button(std::move(button)), m_sounds(sounds) {}

  Enhancements m_page;
  Font m_font;
  Texture m_letters, m_button;
  SoundPlayer* m_sounds;
};

} // namespace vexxed

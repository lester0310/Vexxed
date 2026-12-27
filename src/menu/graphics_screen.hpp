// Draws the page with the graphics settings, and plays its sounds. What it shows and does is in graphics_page.hpp.
#pragma once

#include "audio/sound_player.hpp"
#include "files/font.hpp"
#include "files/game_files.hpp"
#include "files/game_text.hpp"
#include "files/texture.hpp"
#include "menu/graphics_page.hpp"
#include "menu/sharp_words.hpp"

#include <memory>
#include <optional>

namespace vexxed {

class GraphicsScreen {
public:
  // Null if the font of the game is missing. `sounds`: null if it is silent; it must stay where it is.
  static std::unique_ptr<GraphicsScreen> Load(GameFiles& files, SoundPlayer* sounds, SharpWords& words, GraphicsPage page, int language);

  // Once a frame. False: the player has closed it.
  bool Update(float seconds, const LevelLinks::Buttons& buttons);
  // On top of what is there: the level, which shows what the settings do, or nothing
  void Draw(float seconds);

private:
  GraphicsScreen(GraphicsPage page, int language) : m_page(std::move(page)), m_language(language) {}

  GraphicsPage m_page;
  int m_language;
  SoundPlayer* m_sounds = nullptr;
  Font m_font;
  Texture m_letters;
  std::optional<Texture> m_title, m_accept, m_back; // the last two: the buttons
  GameTexts m_texts;
  float m_shown = 0; // seconds
};

} // namespace vexxed

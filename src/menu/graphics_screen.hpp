// Draws the page with the graphics settings, and plays its sounds. What it shows and does is in graphics_page.hpp.
#pragma once

#include "audio/sound_player.hpp"
#include "files/font.hpp"
#include "files/game_files.hpp"
#include "files/game_text.hpp"
#include "files/texture.hpp"
#include "menu/graphics_page.hpp"
#include "menu/port_pages.hpp"
#include "menu/sharp_words.hpp"

#include <memory>
#include <optional>

namespace vexxed {

class GraphicsScreen {
public:
  // Null if the font of the game is missing. `sounds`: null if it is silent; it must stay where it is.
  static std::unique_ptr<GraphicsScreen> Load(GameFiles& files, SoundPlayer* sounds, SharpWords& words, GraphicsPage page, int language,
                                              ControlSettings* controls = nullptr, Cheats* cheats = nullptr);

  // Once a frame. False: the player has closed it.
  bool Update(float seconds, const LevelLinks::Buttons& buttons);
  // On top of what is there: the level, which shows what the settings do, or nothing
  void Draw(float seconds);

private:
  GraphicsScreen(GraphicsPage page, int language, ControlSettings* controls, Cheats* cheats, std::vector<LevelChoice> levels)
      : m_page(std::move(page)), m_language(language) {
    if (controls)
      m_controls.emplace(*controls);
    if (cheats)
      m_cheats.emplace(*cheats, std::move(levels));
  }

  int TabCount() const { return 1 + (m_controls ? 1 : 0) + (m_cheats ? 1 : 0); }

  GraphicsPage m_page;
  std::optional<ControlsPage> m_controls;
  std::optional<CheatsPage> m_cheats;
  int m_tab = 0; // 0 Graphics, 1 Controls, 2 Cheats
  int m_language;
  SoundPlayer* m_sounds = nullptr;
  Font m_font;
  Texture m_letters;
  std::optional<Texture> m_title, m_accept, m_back; // the last two: the buttons
  GameTexts m_texts;
  float m_shown = 0; // seconds
};

} // namespace vexxed

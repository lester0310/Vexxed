// Draws the display of the game over the level. HudItems says what is on it.
#pragma once

#include "menu/countdowns.hpp"
#include "files/font.hpp"
#include "files/game_files.hpp"
#include "files/texture.hpp"
#include "menu/hud_items.hpp"
#include "menu/screen_texts.hpp"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class Hud {
public:
  // Returns null, and a message in `error`, if a picture or the font is missing.
  static std::unique_ptr<Hud> Load(GameFiles& files, std::string& error);

  void Update(const HudValues& values, float seconds) {
    m_items.Update(values, seconds);
    m_hasTouchButtons = values.hasTouchButtons;
  }
  void Draw() const;
  void Draw(const std::vector<Countdown>& countdowns) const;
  struct Label {
    int number;
    float x, y; // of its middle, on the screen
  };
  void Draw(const std::vector<Label>& labels) const;
  void Draw(const std::vector<ScreenText>& texts) const;

private:
  void DrawNumber(const HudItem& item, float side) const;

  HudItems m_items;
  bool m_hasTouchButtons = false;
  std::array<Texture, 8> m_pictures; // one for each HudItem::Kind before Number
  Font m_font;
  Texture m_letters;
  std::optional<Texture> m_behindTime; // the picture behind a countdown
};

} // namespace vexxed

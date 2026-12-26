// Draws the display of the game over the level. HudItems says what is on it.
#pragma once

#include "files/font.hpp"
#include "files/game_files.hpp"
#include "files/texture.hpp"
#include "menu/hud_items.hpp"

#include <array>
#include <memory>
#include <string>

namespace vexxed {

class Hud {
public:
  // Returns null, and a message in `error`, if a picture or the font is missing.
  static std::unique_ptr<Hud> Load(GameFiles& files, std::string& error);

  void Update(const HudValues& values, float seconds) { m_items.Update(values, seconds); }
  void Draw() const;

private:
  void DrawNumber(const HudItem& item, float side) const;

  HudItems m_items;
  std::array<Texture, 6> m_pictures; // one for each HudItem::Kind before Number
  Font m_font;
  Texture m_letters;
};

} // namespace vexxed

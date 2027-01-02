// A small box in the corner of the main menu: there is a newer version. Y opens the page with it, and so does a tap on the box.
#pragma once

#include "files/font.hpp"
#include "files/game_files.hpp"
#include "files/texture.hpp"
#include "menu/menu_finger.hpp"

#include <memory>
#include <optional>
#include <string>

namespace vexxed {

class UpdateNotice {
public:
  static std::unique_ptr<UpdateNotice> Load(GameFiles& files); // null if the font of the game is missing

  void Draw(const std::string& version, int language);
  bool IsOn(const MenuFinger& finger) const; // where it was drawn last

private:
  Font m_font;
  Texture m_letters;
  std::optional<Texture> m_y;
  float m_left = 0, m_top = 0, m_right = 0, m_bottom = 0;
};

} // namespace vexxed

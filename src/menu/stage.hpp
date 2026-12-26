// What a scene shows over the level: texts in a box (see messages.hpp), and dark bars above and below the picture.
#pragma once

#include "files/font.hpp"
#include "files/game_files.hpp"
#include "files/game_text.hpp"
#include "files/links.hpp"
#include "files/texture.hpp"
#include "menu/messages.hpp"

#include <array>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace vexxed {

class Stage {
public:
  // `textFiles`: those that the events will name. Returns null, and a message in `error`, if a picture or a font is missing.
  static std::unique_ptr<Stage> Load(GameFiles& files, const std::set<std::string>& textFiles, int language, std::string& error);

  void Handle(std::size_t object, const LinkEvent& event); // "jmsg" and "jhud"
  std::vector<Messages::Told> Update(float seconds, const Messages::Buttons& buttons);
  void RemoveBars() { m_wantsBars = false, m_bars = 0; } // at once
  bool HasBars() const { return m_wantsBars || m_bars > 0; }
  bool HasController() const { return m_messages.HasController(); }
  void Draw() const;

private:
  struct Letters {
    Font font;
    Texture texture;
  };
  Stage(Letters letters, Letters oldLetters, Texture box, Texture bar)
      : m_letters(std::move(letters)), m_oldLetters(std::move(oldLetters)), m_box(std::move(box)), m_bar(std::move(bar)) {}

  static std::optional<Letters> LoadLetters(GameFiles& files, const std::string& name, std::string& error);
  static std::optional<Texture> LoadPicture(GameFiles& files, const std::string& name, std::string& error);
  std::string FindText(const std::string& file, int number) const;

  Letters m_letters, m_oldLetters;
  Texture m_box, m_bar;
  std::array<std::optional<Texture>, 11> m_buttons;
  std::map<std::string, std::vector<GameTexts>> m_texts; // for each file, first in the language of the player
  Messages m_messages{m_letters.font, m_oldLetters.font};
  bool m_wantsBars = false;
  float m_bars = 0; // how far they have come in
};

} // namespace vexxed

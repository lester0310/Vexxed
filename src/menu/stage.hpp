// What a scene shows over the level: texts in a box (see messages.hpp), and dark bars above and below the picture. Also the name of the
// world when a level begins (see level_name.hpp).
#pragma once

#include "files/font.hpp"
#include "files/game_files.hpp"
#include "files/game_text.hpp"
#include "files/links.hpp"
#include "files/texture.hpp"
#include "input/touch_hints.hpp"
#include "menu/messages.hpp"

#include <array>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <set>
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
  bool WantsBars() const { return m_wantsBars; } // not while they move out
  bool HasBars() const { return m_wantsBars || m_bars > 0; }
  // The buttons for fingers are shown, so the meter of his health is in the upper right corner: the name of the level is written below it.
  void MakeRoomForTouch(bool hasTouchButtons) { m_nameIsLower = hasTouchButtons; }
  bool HasController() const { return m_messages.HasController(); }
  std::vector<TouchAnswer> Answers() const; // of a question that waits, where they are on the screen
  bool HasMessage() const { return m_messages.Now() != nullptr; }
  const Message* Now() const { return m_messages.Now(); }
  // The world he is in: the value 52 of game.hst. Its name is there for some seconds at the start of a level. (The link that shows it again
  // when the value changes is not for the GameCube.)
  void SetWorld(int world) { m_world = world; }
  void SetTitle(std::string title) { m_title = std::move(title); } // of a world that is not in the game, in the letters of the fonts
  void HideBars() { m_showsBars = false; } // for a video: the scene goes on as usual, but without them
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
  void DrawName(float side) const;
  void DrawMessage(const Message& message) const;
  std::array<float, 2> TextCorner() const; // left and top

  Letters m_letters, m_oldLetters;
  int m_language = 0;
  std::set<int> m_lessons; // the numbers of the touch texts that were shown
  Console m_disc = Console::GameCube; // whose buttons the pictures show
  Texture m_box, m_bar;
  std::array<std::optional<Texture>, 11> m_buttons;
  std::map<std::string, std::vector<GameTexts>> m_texts; // for each file, first in the language of the player
  Messages m_messages{m_letters.font, m_oldLetters.font};
  int m_world = 0;
  std::string m_title;
  float m_seconds = 0; // since the start of the level
  bool m_wantsBars = false, m_showsBars = true;
  float m_bars = 0; // how far they have come in
  bool m_nameIsLower = false;
};

} // namespace vexxed

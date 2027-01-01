// Texts of the port's own pages in the five languages of the menus
#pragma once

#include "files/game_text.hpp"
#include "menu/control_settings.hpp"

#include <initializer_list>
#include <string>

namespace vexxed {

struct Words {
  const char *english, *french, *german, *spanish, *italian;
};

// `language`: see LevelLinks::Language
inline std::string Pick(const Words& words, int language) {
  const char* const text = language == 3 ? words.french : language == 4 ? words.german : language == 6 ? words.spanish : language == 7 ? words.italian : words.english;
  return TranslateEscapeSequences(text);
}

// What the player presses to accept and to go back, on the device in use
inline std::string AcceptName(int language) { return NamesKeys() ? Pick({"Enter", "Entr&eacute;e", "Enter", "Enter", "Invio"}, language) : "A"; }
inline std::string BackName(int language) { return NamesKeys() ? Pick({"Escape", "&Eacute;chap", "Escape", "Escape", "Esc"}, language) : "B"; }

// Puts the texts in the place of %1, %2 and %3.
inline std::string Fill(std::string text, std::initializer_list<std::string> parts) {
  char number = '1';
  for (const std::string& part : parts) {
    const std::string code{'%', number++};
    if (const std::size_t at = text.find(code); at != std::string::npos)
      text.replace(at, code.size(), part);
  }
  return text;
}

} // namespace vexxed

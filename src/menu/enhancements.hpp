// The port's own page in the options: things that the original could not do. Each row has a few values to choose from. Without graphics;
// Menus shows it with EnhancementsPage.
//
// To add one: a member of Settings (settings.hpp), its words in enhancements.cpp, and a line in Rows().
#pragma once

#include "menu/settings.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace vexxed {

// The words in the language of the game, in the letters of its fonts
struct EnhancementTexts {
  std::string title, picture, narrow, wide, fullScreen, on, off, back;
};
const EnhancementTexts& TextsOfEnhancements(int language);

class Enhancements {
public:
  explicit Enhancements(int language) : m_texts(TextsOfEnhancements(language)) {}

  struct Row {
    std::string name;
    std::vector<std::string> values;
    std::size_t now;
  };
  std::vector<Row> Rows(const Settings& settings) const;
  std::size_t Chosen() const { return m_chosen; }
  const EnhancementTexts& Texts() const { return m_texts; }

  enum class Answer { Nothing, Moved, Changed, Closed };
  // `pressed`: a sum of MenuButton
  Answer Press(std::uint32_t pressed, Settings& settings);

private:
  const EnhancementTexts& m_texts;
  std::size_t m_chosen = 0;
};

} // namespace vexxed

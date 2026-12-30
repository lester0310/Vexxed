// The page with the mods of the player: its rows, which of them has the focus, and what the buttons do. Without graphics.
//
// First come the two ways to import, then the mods, the strongest first. A switches a mod on or off, Y makes it stronger, and X pressed
// twice deletes it.
#pragma once

#include "game/level_links.hpp"
#include "menu/port_pages.hpp"
#include "mods/mod_library.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace vexxed {

class ModsPage {
public:
  // Lets the player choose a folder or a .zip file. It goes to ModLibrary::Import later.
  using Choose = std::function<void(bool isFolder)>;
  struct Row {
    std::string name, value; // in the letters of the game's fonts
    bool isOn = true;
  };

  // `library` must stay where it is.
  ModsPage(ModLibrary& library, Choose choose);

  // Once a frame. ModLibrary::Update belongs to the program: an import goes on without the page.
  PortPageHappened Update(float seconds, const LevelLinks::Buttons& buttons);

  std::size_t FirstMod() const { return m_library.offersFolders ? 2 : 1; } // the number of its row
  std::size_t RowCount() const { return FirstMod() + m_library.Mods().size(); }
  Row RowAt(std::size_t number, int language) const;
  std::size_t Focus() const { return m_focus; }
  void SetFocus(std::size_t row); // for a finger
  bool IsAsking() const { return m_asksToDelete || m_library.Asks() != nullptr; } // it waits for a yes or a no
  bool IsOnMod() const { return m_focus >= FirstMod(); }
  // Below the rows. `isNote`: it needs the attention of the player.
  std::string Explanation(int language, bool& isNote) const;

private:
  ModLibrary& m_library;
  Choose m_choose;
  std::size_t m_focus = 0;
  bool m_asksToDelete = false, m_hasChanged = false; // since the focus moved
  float m_repeatsIn = 0;
};

std::string ModsTitle(int language);
std::string DeleteHint(int language);   // for X
std::string StrongerHint(int language); // for Y

// Letters that the fonts do not have become a question mark. `text`: UTF-8
std::string ToFontLetters(std::string_view text);

} // namespace vexxed

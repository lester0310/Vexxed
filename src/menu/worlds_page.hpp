// The page with the worlds that players have made, see files/custom_worlds.hpp: its rows, and what the buttons do. Without graphics.
//
// A goes into a world. X pressed twice erases what Vexx has reached there.
#pragma once

#include "files/custom_worlds.hpp"
#include "game/level_links.hpp"
#include "menu/port_pages.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace vexxed {

class WorldsPage {
public:
  struct Host {
    std::function<std::vector<CustomWorld>()> find;
    std::function<int(const CustomWorld&)> heartsIn; // that he has
    std::function<void(const CustomWorld&)> play, erase;
  };
  struct Row {
    std::string name, value; // in the letters of the game's fonts
  };

  explicit WorldsPage(Host host) : m_host(std::move(host)) { Refresh(); }

  void Refresh(); // looks for the worlds again. The one with the focus keeps it.
  void FocusOn(const std::string& level);
  PortPageHappened Update(float seconds, const LevelLinks::Buttons& buttons);

  std::size_t RowCount() const { return m_worlds.size(); }
  Row RowAt(std::size_t number) const;
  std::size_t Focus() const { return m_focus; }
  void SetFocus(std::size_t row); // for a finger
  std::string FocusedLevel() const { return m_worlds.empty() ? std::string() : m_worlds[m_focus].level; }
  // Below the rows. `isNote`: it needs the attention of the player.
  std::string Explanation(int language, bool& isNote) const;

private:
  Host m_host;
  std::vector<CustomWorld> m_worlds;
  std::vector<int> m_found; // hearts, of each
  std::size_t m_focus = 0;
  bool m_asksToErase = false;
  float m_repeatsIn = 0;
};

std::string WorldsTitle(int language);
std::string EraseHint(int language); // for X

} // namespace vexxed

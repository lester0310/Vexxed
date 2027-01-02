// Draws the pages with the graphics settings, the controls, the cheats, the mods, the worlds and the help, and plays their sounds. What they show
// and do is in graphics_page.hpp, port_pages.hpp, mods_page.hpp, worlds_page.hpp and help_page.hpp.
#pragma once

#include "menu/disc_page.hpp"
#include "audio/sound_player.hpp"
#include "files/font.hpp"
#include "files/game_files.hpp"
#include "files/game_text.hpp"
#include "files/texture.hpp"
#include "menu/graphics_page.hpp"
#include "menu/help_page.hpp"
#include "menu/mods_page.hpp"
#include "menu/page_taps.hpp"
#include "menu/port_pages.hpp"
#include "menu/sharp_words.hpp"
#include "menu/worlds_page.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vexxed {

class GraphicsScreen {
public:
  // Null if the font of the game is missing. `sounds`: null if it is silent; it must stay where it is.
  static std::unique_ptr<GraphicsScreen> Load(GameFiles& files, SoundPlayer* sounds, SharpWords& words, GraphicsPage page, int language,
                                              ControlSettings* controls = nullptr, Cheats* cheats = nullptr, ModLibrary* mods = nullptr,
                                              ModsPage::Choose chooseMod = {}, bool startsWithMods = false);

  // Once a frame. False: the player has closed it. `finger`: null if there is none
  bool Update(float seconds, const LevelLinks::Buttons& buttons, const MenuFinger* finger = nullptr);
  // Shows only the question to change the disc instead of the settings. `change` is called if the answer is yes.
  void AskDiscChange(std::function<void()> change) {
    m_changeDisc = std::move(change);
    m_tabs = {Tab::Disc};
    m_tab = 0;
  }
  // Adds the page with the worlds. `starts`: it is the first one to be seen
  using ReadPicture = std::function<std::optional<Texture>(const std::string& level)>; // of a world; nothing: it has none
  void OfferWorlds(WorldsPage::Host host, ReadPicture picture, bool starts, const std::string& focus);
  void OfferHelp(HelpPage::Host host) {
    m_help.emplace(std::move(host));
    m_tabs.push_back(Tab::Help);
  }
  bool ShowsMods() const { return Now() == Tab::Mods; }
  // On top of what is there: the level, which shows what the settings do, or nothing
  void Draw(float seconds);

private:
  GraphicsScreen(GraphicsPage page, int language, ControlSettings* controls, Cheats* cheats, std::vector<LevelChoice> levels)
      : m_page(std::move(page)), m_language(language) {
    m_controlSettings = controls;
    if (controls)
      m_controls.emplace(*controls, ControlsKindNow());
    if (cheats)
      m_cheats.emplace(*cheats, std::move(levels));
  }

  enum class Tab { Graphics, Controls, Cheats, Mods, Worlds, Help, Disc };
  int TabCount() const { return static_cast<int>(m_tabs.size()); }
  Tab Now() const { return m_tabs[static_cast<std::size_t>(m_tab)]; }
  std::string TitleOf(Tab tab) const;
  void SetTab(int tab);
  void SetFocus(std::size_t row); // of the page that is shown

  GraphicsPage m_page;
  std::optional<ControlsPage> m_controls; // for the keyboard or for the controller, whichever is there
  const ControlSettings* m_controlSettings = nullptr; // null: there are none
  std::optional<CheatsPage> m_cheats;
  std::optional<ModsPage> m_mods;
  std::optional<WorldsPage> m_worlds;
  std::optional<HelpPage> m_help;
  ReadPicture m_readPicture;
  std::string m_pictured; // the world that m_picture belongs to
  std::optional<Texture> m_picture;
  std::function<void()> m_changeDisc;
  std::vector<Tab> m_tabs{Tab::Graphics};
  int m_tab = 0; // its number in m_tabs
  int m_language;
  SoundPlayer* m_sounds = nullptr;
  Font m_font;
  Texture m_letters;
  std::optional<Texture> m_title, m_accept, m_back, m_x, m_y; // all but the first: the buttons
  GameTexts m_texts;
  float m_shown = 0; // seconds
  PageLayout m_layout; // what was drawn last
  PageTaps m_taps;
};

} // namespace vexxed

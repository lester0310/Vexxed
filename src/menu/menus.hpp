// The menus that are open, the last one on top. They lie over a level (the "world"), or fill the screen alone.
//
// Links of a menu ask for another menu or for a level with the event "Level". Its DO says what happens to those that are open:
//   1 the menu on top makes room for the new one   0x80 all levels do, also the world   0x10 the new one comes on top
//   2, 4 remember the new one, or this one, for later (an empty name takes it back)   8 forget those   0x100, 0x20 see Change
//   0x400 close it   0x40, 0x200, 0x800 only load something early; the port does not need this
// The rules follow CLinkEventToChangeLevel in link_events_part2.cpp and CGame in game_main_loop.cpp of Vexx Decompiled.
#pragma once

#include "menu/graphics_screen.hpp"
#include "menu/menu_screen.hpp"
#include "menu/port_entries.hpp"
#include "menu/saved_games.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vexxed {

class Menus {
public:
  struct World { // a level that is no menu
    std::string level, entrance;
  };
  // What the program does for the menus. Any of them may be empty.
  struct Program {
    std::function<void(const std::string& name, float volume)> playMovie; // call EndMovie at its end; empty name: stop it
    std::function<void(bool paused)> pauseMovie;
    std::function<void(int mode)> setSoundMode;
  };

  // `files` and `sounds` must stay where they are. `sounds`: null if it is silent
  Menus(GameFiles& files, ParticleEffects::Files effectFiles, SoundPlayer* sounds, SavedGames savedGames, Program program);

  // Without this, there is no page with graphics settings. `settings` must stay where they are; the program looks at them each frame.
  void OfferGraphics(GraphicsSettings& settings, GraphicsPage::Choices choices, ControlSettings* controls = nullptr, Cheats* cheats = nullptr);
  bool ShowsGraphics() const { return m_graphics != nullptr; }
  // Without this, there is no page with mods. It needs the one with graphics settings, too. `library` must stay where it is.
  void OfferMods(ModLibrary& library, ModsPage::Choose choose) { m_mods = {&library, std::move(choose)}; }
  // Without this, there is no page with the worlds that players have made. It needs the graphics settings, too.
  void OfferWorlds() { m_hasWorlds = true; }
  // Which level the player is in from now on. A world has values of its own, see SavedGames; this changes `saved` to them, or back.
  void ComeTo(const std::string& level);
  bool SaveWorld(const LevelLinks::SavedValues& values) { return m_savedGames.SaveWorld(values); }
  // Without this, the options have no "Change Disc". It needs the graphics settings, too.
  void OfferDiscChange(std::function<void()> change) { m_changeDisc = std::move(change); }
  // Without this, there is no page "Help". It needs the graphics settings, too.
  void OfferHelp(HelpPage::Host host) { m_help = std::move(host); }
  bool IsMainMenu() const { return Top() && Top()->Name() == kMainMenu && !m_graphics; } // and nothing is over it
  bool ShowsMods() const { return m_graphics && m_graphics->ShowsMods(); }

  // Without this, the enlarged words are made again at each start, see SharpWords.
  void KeepWordsIn(std::filesystem::path folder) { m_words.KeepIn(std::move(folder)); }

  // Whether this level consists of widgets. Others are worlds, also the one behind the main menu.
  static bool IsMenu(const LinkedLevel& level);

  // Opens a menu on top of the others. Asks for a world if it is one.
  void Open(const std::string& level);
  // The screen with the flags, and then this menu
  void AskLanguage(const std::string& afterwards);
  void CloseAll();
  void WarpTo(std::string level, std::string entrance = {}) { CloseAll(); m_wanted = World{std::move(level), std::move(entrance)}; }
  void ClosePopup(); // the level that opened it has ended
  // Vexx's level ends, and this one comes instead: the films in the middle and at the end of the game, and the credits
  void LeaveWorldFor(const std::string& level);
  bool IsOpen() const { return !m_screens.empty(); }
  // Whether the world must stand still
  bool StopsWorld() const { return m_stopsWorld && IsOpen(); }

  // The world that is wanted since the last call
  std::optional<World> TakeWorld() { return std::exchange(m_wanted, std::nullopt); }
  // For the links of a world, so that they can open menus too
  LevelLinks::Output& ForWorld() { return m_forWorld; }
  // The same for a world in which Vexx plays. He goes to other worlds without the menus, and only the front end and
  // Darby's head can be on top of it.
  LevelLinks::Output& ForPlay() { return m_forPlay; }

  // Once a frame, before Draw. `finger`: one that is on the screen beside the buttons there, or null
  void Update(float seconds, const LevelLinks::Buttons& buttons, const MenuFinger* finger = nullptr);
  void Draw(float seconds, bool everything);
  void EndMovie(); // it has come to its end. PlayMovie may call it too.
  void AddPlayedTime(double seconds) { m_savedGames.AddPlayedTime(seconds); }
  double PlayedTime() const { return m_savedGames.PlayedTime(); }

  // Of the whole game. The menus change them, and so do levels.
  LevelLinks::SavedValues saved;
  int language = 2; // see LevelLinks::Language
  int chosenLanguage = 0; // by the player, now or at an earlier start; 0: none yet
  const LevelLinks::SavedValues& FirstValues() const { return m_firstValues; }
  const LevelLinks::SavedValues& PassingValues() const { return m_passingValues; }
  const MenuScreen* Top() const { return m_screens.empty() ? nullptr : m_screens.back().get(); }

private:
  class ForWorldOutput : public LevelLinks::Output {
  public:
    explicit ForWorldOutput(Menus& menus) : m_menus(menus) {}
    bool ChangeLevels(const LevelLinks::LevelChange& change) override;
    void PlayMovie(std::size_t object, const std::string& name, float volume) override;
    void PauseMovie(bool paused) override;
    void SetSoundMode(int mode) override;

  private:
    Menus& m_menus;
  };
  class ForPlayOutput : public LevelLinks::Output {
  public:
    explicit ForPlayOutput(Menus& menus) : m_menus(menus) {}
    bool ChangeLevels(const LevelLinks::LevelChange& change) override;

  private:
    Menus& m_menus;
  };
  struct Request {
    const MenuScreen* from; // null: the world
    LevelLinks::LevelChange change;
  };

  void Change(const Request& request);
  void Load(const std::string& level, const std::string& entrance);
  enum class FirstPage { Graphics, Mods, Worlds };
  void OpenGraphics(FirstPage first = FirstPage::Graphics);
  WorldsPage::Host ForWorlds();
  bool HasWorlds() { return m_hasWorlds && !FindCustomWorlds(m_files).empty(); }
  void OpenDiscQuestion();
  void Close(std::size_t number);
  void KeepSaved(MenuScreen& screen);
  void UpdatePopup(float seconds);
  LevelLinks::Buttons WithFinger(const LevelLinks::Buttons& buttons, const MenuFinger* finger);
  void PlayMovie(const MenuScreen* from, const std::string& name, float volume);
  void PauseMovie(bool paused);

  GameFiles& m_files;
  ParticleEffects::Files m_effectFiles;
  SoundPlayer* m_sounds;
  Program m_program;
  SavedGames m_savedGames;
  LevelLinks::SavedValues m_firstValues, m_passingValues;
  std::vector<std::pair<LinkEvent, float>> m_cardEvents; // and how many seconds until the answer
  struct Offer {
    GraphicsSettings* settings;
    GraphicsSettings started;
    GraphicsPage::Choices choices;
    ControlSettings* controls = nullptr;
    Cheats* cheats = nullptr;
  };
  std::optional<Offer> m_offer;
  std::pair<ModLibrary*, ModsPage::Choose> m_mods{};
  std::function<void()> m_changeDisc;
  std::optional<HelpPage::Host> m_help;
  bool m_hasWorlds = false, m_isPlaying = false; // Vexx is in a level, not behind the main menu
  bool m_showedWorlds = false;                   // the main menu that is open has an entry for them
  std::string m_lastWorld;
  std::unique_ptr<GraphicsScreen> m_graphics; // null: it is not open. It covers all menus, and they stand still.
  std::pair<std::unique_ptr<GraphicsScreen>, int> m_closedGraphics; // as in m_closed
  const MenuScreen* m_movieFrom = nullptr; // the menu that started the movie
  std::string m_movieName;
  ForWorldOutput m_forWorld{*this};
  ForPlayOutput m_forPlay{*this};
  SharpWords m_words;
  std::vector<std::unique_ptr<MenuScreen>> m_screens;
  std::vector<std::pair<std::unique_ptr<MenuScreen>, int>> m_closed; // the graphics may still need them for so many frames
  // Darby's head beside his messages. It lies over the game, feels no buttons and stops nothing.
  std::unique_ptr<MenuScreen> m_popup; // null: it is not there
  struct PopupChange {
    std::string level; // empty: it closes
    LevelLinks::SavedValues before; // as they were then. It hears which message has begun since.
  };
  std::optional<PopupChange> m_popupChange;
  std::string m_afterLanguage;
  std::vector<Request> m_requests;
  std::vector<std::string> m_pending;
  std::optional<World> m_wanted;
  std::uint32_t m_fingerHeld = 0; // the buttons of the finger in the last frame
  bool m_stopsWorld = false, m_moviePlaying = false, m_movieEnded = false;
  bool m_isNew = true, m_isPopupNew = false; // everything must be drawn, see DrawModels
};

} // namespace vexxed

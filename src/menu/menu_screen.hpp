// One screen of the menus: a level of the game that consists of widgets (see widgets.hpp), with its links, particle effects and
// sounds. What leads to other screens, levels or movies goes to the Host.
#pragma once

#include "animation/face.hpp"
#include "audio/level_sounds.hpp"
#include "files/animation.hpp"
#include "files/font.hpp"
#include "files/game_files.hpp"
#include "files/game_text.hpp"
#include "files/texture.hpp"
#include "game/level_effects.hpp"
#include "game/level_links.hpp"
#include "game/screen_flash.hpp"
#include "input/touch_controls.hpp"
#include "menu/menu_taps.hpp"
#include "menu/text_iterator.hpp"
#include "menu/sharp_words.hpp"
#include "menu/widgets.hpp"
#include "video/level_reactions.hpp"
#include "video/particle_effects.hpp"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>

namespace vexxed {

class MenuScreen : private LevelLinks::Output {
public:
  // All functions may be called during Update. The screen must not be destroyed before it ends.
  struct Host {
    std::function<void(MenuScreen&, const LevelLinks::LevelChange&)> changeLevels;
    std::function<void(MenuScreen&, const std::string& name, float volume)> playMovie; // empty name: the movie ends
    std::function<void(bool paused)> pauseMovie;
    std::function<void(int mode)> setSoundMode;
    std::function<void(MenuScreen&, const LinkEvent&)> useMemoryCard;
    SharpWords* words = nullptr; // enlarges the small pictures of words, if there
  };

  // Changes the level before the menu opens. May be empty
  using Prepare = std::function<void(LinkedLevel&)>;

  // `name`: as in the archive. `files` and `sounds` must stay where they are. `sounds`: null if it is silent
  static std::unique_ptr<MenuScreen> Load(const std::string& name, GameFiles& files, const ParticleEffects::Files& effectFiles, SoundPlayer* sounds,
                                          LevelLinks::SavedValues saved, int language, Host host, const Prepare& prepare, std::string& error);

  // Only the texts and pictures of a level where Vexx plays, on top of it. Null if it has none. `level` and `reactions` must stay
  // where they are; `reactions` tells it what changes, see LevelReactions::SetWidgets. Call Draw, but not Update.
  static std::unique_ptr<MenuScreen> ForLevel(const LinkedLevel& level, LevelReactions& reactions, GameFiles& files);

  // The buttons that a finger holds, see MenuTaps. Once a frame, before Update. `finger`: null if there is none
  std::uint32_t Feel(const MenuFinger* finger);
  LevelLinks::Buttons Adapt(const LevelLinks::Buttons& buttons); // to this menu, see menu_taps.hpp
  // Once a frame. `buttons`: see LevelLinks::SetButtons; none if another screen is on top
  void Update(float seconds, const LevelLinks::Buttons& buttons);
  // On top of what is there. `everything`: see DrawModels
  void Draw(float seconds, bool everything);
  LevelLinks::Output& ForLinks() { return *this; }
  void EndSounds(); // of the menu, but not those that outlive it

  const std::string& Name() const { return m_name; }
  LevelLinks& Links() { return m_shown.reactions->Links(); }
  const Widgets& AllWidgets() const { return *m_widgets; }
  // The button to which the thumb slides from Crouch in the lesson whose box is shown now, see FindLessonPicture
  std::optional<TouchButton> TaughtSlide() const;
  void TellAll(const LinkTrigger& trigger) { m_shown.reactions->TellAll(trigger); }
  void ShareSaved(const LevelLinks::SavedValues& values) { m_shown.reactions->ShareSaved(values); }

  MenuScreen(const MenuScreen&) = delete;
  MenuScreen& operator=(const MenuScreen&) = delete;

private:
  struct Letters {
    Font font;
    Texture texture;
  };

  MenuScreen(std::string name, GameFiles& files, Host host) : m_name(std::move(name)), m_files(&files), m_console(files.Main().MadeFor()), m_host(std::move(host)) {}

  bool ChangeLevels(const LevelLinks::LevelChange& change) override;
  void ChangeWidget(std::size_t object, const LinkEvent& event) override;
  std::size_t FindFocus(std::size_t object, LevelLinks::FocusWay way, float tolerance, bool goesAround) override;
  void SetFocusable(std::size_t object, bool canHaveFocus) override { m_widgets->SetFocusable(object, canHaveFocus); }
  std::string AskIterator(std::size_t object, std::size_t from, std::string_view name) override;
  float ReadingTime(std::size_t widget) override;
  void PlayMovie(std::size_t object, const std::string& name, float volume) override;
  void PauseMovie(bool paused) override;
  void SetSoundMode(int mode) override;
  void UseMemoryCard(std::size_t object, const LinkEvent& event) override;

  void LoadPictures();
  void LoadModels();
  void ChangeMode(std::size_t character, const LinkedLevel::Mode& mode);
  void MoveCharacters(float seconds);
  void ChangeLetters(float seconds);
  const Texture* GetPicture(const Widget& widget);
  const Letters* GetLetters(const std::string& name);
  const GameTexts& GetTexts(const std::string& file);
  const std::string& GetText(const std::string& file, int number);
  std::vector<int> NumbersOf(const std::string& file); // of its texts, also in the language of now
  Widgets::Writing Write(const Widget& widget);
  void DrawPicture(const Widget& widget);
  float LessonLabelWidth(const Widget& label); // how much room it has before the first picture of a button; 0: all it wants
  void DrawTapToStart(const Widget::Box& box, float opacity); // in the place of the picture "Press Start"
  void DrawText(const Widget& widget);
  void DrawText(const Widget& widget, const std::string& font, float opacity);

  std::string m_name;
  GameFiles* m_files; // null: everything has been read
  Console m_console;  // of the disc; it is still asked for when the files are closed (the lessons of a level)
  Host m_host;
  struct Shown {
    const LinkedLevel* level;
    LevelReactions* reactions;
  };
  std::optional<LinkedLevel> m_level; // its own. Those of a level where Vexx plays are only in `m_shown`
  Shown m_shown{};
  std::optional<Widgets> m_widgets;
  std::string m_touchText; // the last one, see GetText
  MenuTaps m_taps;
  // Files that could not be read are here too, so that they are not tried again
  std::map<std::string, std::unique_ptr<Texture>> m_pictures;
  std::map<std::string, std::unique_ptr<Letters>> m_letters;
  std::map<std::string, GameTexts> m_texts;
  std::map<std::size_t, TextIterator> m_iterators; // by their object
  struct Movement {
    std::optional<Animation> animation;
    std::vector<Matrix> bones;
    float speed = 1, time = 0;
    bool repeats = true;
    std::optional<Face> face;
    FaceClip clip; // the expressions of the animation
  };
  struct Translation { // of an Astaran text
    std::string text;
    float progress = 1;
  };

  std::vector<PlacedModel> m_models; // there are none
  std::vector<PlacedCharacter> m_characters; // the hearts, or Darby's head
  std::vector<std::vector<std::size_t>> m_characterObjects; // which objects look like each of them
  std::vector<Movement> m_movements;         // of each of them
  std::map<std::size_t, Translation> m_translations;
  SolidWorld m_solids;
  ParticleEffects m_effects;
  ScreenFlashes m_flashes;
  std::optional<LevelSounds> m_sounds;
  std::unique_ptr<LevelReactions> m_reactions;
};

} // namespace vexxed

#include "menus.hpp"

#include "menu/graphics_entry.hpp"
#include "mods/picture_file.hpp"
#include "video/flying_camera.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace vexxed {
namespace {

enum Action : std::uint32_t {
  kReplace = 1, kRemember = 2, kRememberThis = 4, kForget = 8, kOnTop = 0x10, kReplaceAll = 0x80, kClose = 0x400
};
constexpr std::uint32_t kOthersGoOn = 2; // an option
constexpr int kFramesInFlight = 4;
constexpr float kCardTime = 0.1f; // seconds that a memory card needs at least. The menus set values while they wait for it.

} // namespace

Menus::Menus(GameFiles& files, ParticleEffects::Files effectFiles, SoundPlayer* sounds, SavedGames savedGames, Program program)
    : saved(savedGames.FirstValues()), m_files(files), m_effectFiles(std::move(effectFiles)), m_sounds(sounds), m_program(std::move(program)),
      m_savedGames(std::move(savedGames)), m_firstValues(saved), m_passingValues(m_savedGames.PassingValues()) {}

bool Menus::IsMenu(const LinkedLevel& level) {
  bool hasScreen = false;
  for (const LinkedLevel::Object& object : level.objects) {
    if (SameName(object.type->file, "data/actors/jinx/jinx.atr") || object.type->file.ends_with("jinx.atr")) // Vexx
      return false;
    hasScreen = hasScreen || SameName(object.type->code, "Widget: screen proxy");
  }
  return hasScreen;
}

bool Menus::ForWorldOutput::ChangeLevels(const LevelLinks::LevelChange& change) {
  m_menus.m_requests.push_back({nullptr, change});
  return true;
}
// The other actions only keep levels in memory.
bool Menus::ForPlayOutput::ChangeLevels(const LevelLinks::LevelChange& change) {
  if (change.level.ends_with(LinkedLevel::kDarbysHead)) {
    if ((change.actions & kOnTop) != 0)
      m_menus.m_popupChange = PopupChange{change.level, m_menus.saved};
    else if ((change.actions & kClose) != 0)
      m_menus.m_popupChange = PopupChange{};
    return true;
  }
  if (!m_menus.m_savedGames.World().empty() && change.level.ends_with("\\ingamesave.atr"))
    return true; // the world has only one saved game, so there is nothing to ask. KeepHeart writes it.
  const bool isBreakout = change.level.ends_with("\\breakoutgameoverscreen.atr"); // it lies over the game
  const bool isFrontEnd = change.level.find("\\frontend\\") != std::string::npos || isBreakout;
  if ((change.actions & (kReplace | kReplaceAll | kOnTop)) != 0 && !isFrontEnd)
    return false; // Vexx goes there
  if (isFrontEnd && (change.actions & (kReplace | kReplaceAll | kOnTop)) != 0) {
    LevelLinks::LevelChange wanted = change;
    if ((wanted.actions & kReplace) != 0)
      wanted.actions |= kReplaceAll; // the world ends too
    m_menus.m_requests.push_back({nullptr, wanted});
  }
  return true;
}
void Menus::ForWorldOutput::PlayMovie(std::size_t, const std::string& name, float volume) {
  m_menus.PlayMovie(nullptr, name, volume);
}
void Menus::ForWorldOutput::PauseMovie(bool paused) { m_menus.PauseMovie(paused); }
void Menus::ForWorldOutput::SetSoundMode(int mode) {
  if (m_menus.m_program.setSoundMode)
    m_menus.m_program.setSoundMode(mode);
}

void Menus::Open(const std::string& level) {
  m_stopsWorld = true;
  Load(CleanFileName(level), "");
}

void Menus::OfferGraphics(GraphicsSettings& settings, GraphicsPage::Choices choices, ControlSettings* controls, Cheats* cheats) {
  m_offer = {&settings, settings, std::move(choices), controls, cheats};
}

static std::optional<Texture> ReadWorldPicture(GameFiles& files, const std::string& level) {
  std::string error;
  const auto file = files.Read(WorldPictureName(level), error);
  const auto picture = file ? PictureFile::Read(*file, error) : std::nullopt;
  if (file && !picture)
    std::fprintf(stderr, "WARNING: The picture of %s cannot be shown: %s\n", level.c_str(), error.c_str());
  return picture ? std::optional(picture->ToTexture()) : std::nullopt;
}

WorldsPage::Host Menus::ForWorlds() {
  return {[this] { return FindCustomWorlds(m_files); },
          [this](const CustomWorld& world) { return m_savedGames.CountWorldHearts(CustomWorldKey(world.level), world.hearts); },
          [this](const CustomWorld& world) { WarpTo(world.level); },
          [this](const CustomWorld& world) { m_savedGames.EraseWorld(CustomWorldKey(world.level)); }};
}

void Menus::OpenGraphics(FirstPage first) {
  if (!m_offer || m_graphics)
    return;
  m_graphics = GraphicsScreen::Load(m_files, m_sounds, m_words, GraphicsPage(*m_offer->settings, m_offer->choices, m_offer->started), language,
                                    m_offer->controls, m_offer->cheats, m_mods.first, m_mods.second, first == FirstPage::Mods);
  if (m_graphics && m_hasWorlds && !m_isPlaying) // or a game that is not saved would be lost
    m_graphics->OfferWorlds(ForWorlds(), [this](const std::string& level) { return ReadWorldPicture(m_files, level); }, first == FirstPage::Worlds, m_lastWorld);
}

void Menus::ComeTo(const std::string& level) {
  m_isPlaying = !level.empty() && level.find("\\frontend\\") == std::string::npos;
  if (IsCustomWorld(level)) {
    m_lastWorld = level;
    if (m_savedGames.World() != CustomWorldKey(level))
      saved = m_savedGames.EnterWorld(CustomWorldKey(level), saved);
  } else {
    saved = m_savedGames.LeaveWorld(saved);
  }
}

void Menus::OpenDiscQuestion() {
  OpenGraphics(); // the same screen, with the question alone
  if (m_graphics && m_changeDisc)
    m_graphics->AskDiscChange(m_changeDisc);
}

bool Menus::IsPauseMenu() const { return !m_screens.empty() && m_screens.back()->Name() == kPauseMenu; }

void Menus::AskLanguage(const std::string& afterwards) {
  m_afterLanguage = afterwards;
  Open(kLanguageMenu);
}

void Menus::LeaveWorldFor(const std::string& level) {
  CloseAll();
  m_isPlaying = false;
  if (level == kWorldsPage)
    Open(kMainMenu); // it is behind the page
  Open(level);
  if (!m_wanted)
    m_wanted = World{};
}

void Menus::Load(const std::string& level, const std::string& entrance) {
  if (level == kGraphicsPage)
    return OpenGraphics();
  if (level == kModsPage)
    return OpenGraphics(FirstPage::Mods);
  if (level == kWorldsPage)
    return OpenGraphics(FirstPage::Worlds);
  if (level == kDiscPage)
    return OpenDiscQuestion();
  std::string error;
  const auto read = [&](const std::string& name, std::string& message) { return m_files.Read(name, message); };
  const auto links = LinkedLevel::Load(level, read, error);
  if (!links) {
    std::fprintf(stderr, "WARNING: %s cannot be opened: %s\n", level.c_str(), error.c_str());
    return;
  }
  if (!IsMenu(*links)) {
    m_wanted = World{level, entrance};
    return;
  }
  if (level == kMainMenu)
    m_showedWorlds = HasWorlds();
  if (level == kOptionsMenu)
    m_afterLanguage.clear(); // from now on, the choice of a language leads back to here
  MenuScreen::Host host;
  host.changeLevels = [this](MenuScreen& screen, const LevelLinks::LevelChange& change) { m_requests.push_back({&screen, change}); };
  host.playMovie = [this](MenuScreen& screen, const std::string& name, float volume) { PlayMovie(&screen, name, volume); };
  host.pauseMovie = [this](bool paused) { PauseMovie(paused); };
  host.setSoundMode = [this](int mode) {
    if (m_program.setSoundMode)
      m_program.setSoundMode(mode);
  };
  host.useMemoryCard = [this](MenuScreen&, const LinkEvent& event) { m_cardEvents.emplace_back(event, kCardTime); };
  host.words = &m_words;
  auto screen = MenuScreen::Load(level, m_files, m_effectFiles, m_sounds, saved, language, std::move(host),
                                 [&](LinkedLevel& opened) { AddPortEntries(level, language, m_afterLanguage, opened, m_mods.first != nullptr, m_changeDisc != nullptr, m_showedWorlds); }, error);
  if (!screen) {
    std::fprintf(stderr, "WARNING: The menu %s cannot be opened: %s\n", level.c_str(), error.c_str());
    return;
  }
  std::printf("Menu %s\n", level.c_str());
  std::fflush(stdout);
  screen->Links().SetFirstValues(&m_firstValues);
  screen->Links().SetPassingValues(&m_passingValues);
  m_screens.push_back(std::move(screen));
  m_isNew = true;
  m_screens.back()->Update(0, {}); // hides what must not be seen, before it is drawn for the first time
  KeepSaved(*m_screens.back());
}

void Menus::KeepSaved(MenuScreen& screen) {
  saved = screen.Links().Saved();
  language = screen.Links().Language();
}

void Menus::PlayMovie(const MenuScreen* from, const std::string& name, float volume) {
  m_movieFrom = name.empty() ? nullptr : from;
  if (name.empty()) {
    if (std::exchange(m_moviePlaying, false)) {
      m_movieEnded = true; // stopping a playing movie counts as ended (CStreamingVideoManager::StopNow)
      if (m_program.playMovie)
        m_program.playMovie("", 0);
    }
    return;
  }
  m_movieName = name;
  if (!m_program.playMovie) {
    m_moviePlaying = false;
    m_movieEnded = true; // without a player it is as if it were very short
    return;
  }
  m_moviePlaying = true;
  m_program.playMovie(name, volume);
}

void Menus::PauseMovie(bool paused) {
  if (m_moviePlaying && m_program.pauseMovie)
    m_program.pauseMovie(paused);
}

void Menus::Close(std::size_t number) {
  if (m_movieFrom == m_screens[number].get()) { // the movie ends with its menu, and nobody waits for that
    m_movieFrom = nullptr;
    m_moviePlaying = false;
    if (m_program.playMovie)
      m_program.playMovie("", 0);
  }
  m_screens[number]->EndSounds();
  m_closed.emplace_back(std::move(m_screens[number]), kFramesInFlight);
  m_screens.erase(m_screens.begin() + static_cast<std::ptrdiff_t>(number));
}

void Menus::CloseAll() {
  while (!m_screens.empty())
    Close(m_screens.size() - 1);
}

void Menus::Change(const Request& request) {
  const auto& [actions, options, wanted, entrance] = request.change;
  const auto from = std::find_if(m_screens.begin(), m_screens.end(), [&](const auto& screen) { return screen.get() == request.from; });
  if (request.from && request.from->Name() == kLanguageMenu)
    chosenLanguage = language; // the choice has been made
  if ((actions & kForget) != 0)
    m_pending.clear();
  if ((actions & kRemember) != 0 && !wanted.empty())
    m_pending.push_back(wanted);
  if ((actions & kRememberThis) != 0 && request.from)
    m_pending.push_back(request.from->Name());
  if ((actions & kClose) != 0) {
    if (from != m_screens.end())
      Close(static_cast<std::size_t>(from - m_screens.begin()));
    else if (!request.from && !m_screens.empty())
      Close(m_screens.size() - 1);
  }
  if ((actions & (kReplace | kReplaceAll | kOnTop)) == 0)
    return;
  std::string level = wanted;
  if (level.empty() && !m_pending.empty()) {
    level = m_pending.back();
    m_pending.pop_back();
  }
  if (level.empty()) { // CJinxedGame: the menu on top ends even if nothing comes after it
    if ((actions & kReplace) != 0 && from != m_screens.end())
      Close(static_cast<std::size_t>(from - m_screens.begin()));
    return;
  }
  // "Quit" and the end of the last life lead to the first pictures of the game. From a world, the way back to the others is shorter.
  if ((actions & kReplaceAll) != 0 && !m_savedGames.World().empty() && level.ends_with("legalscreen.atr"))
    return LeaveWorldFor(kWorldsPage);
  if ((actions & kReplaceAll) != 0)
    CloseAll();
  else if ((actions & kReplace) != 0 && !m_screens.empty())
    Close(m_screens.size() - 1);
  Load(level, entrance);
  m_stopsWorld = (options & kOthersGoOn) == 0;
  if ((actions & kReplaceAll) != 0 && !m_wanted)
    m_wanted = World{}; // the old one ends
}

void Menus::EndMovie() {
  m_moviePlaying = false;
  m_movieEnded = true;
}

void Menus::ClosePopup() {
  m_popupChange.reset();
  if (m_popup)
    m_closed.emplace_back(std::move(m_popup), kFramesInFlight);
}

// CSynchronized waits until his voice comes from the disc. Here it is there at once.
void Menus::UpdatePopup(float seconds) {
  if (const auto change = std::exchange(m_popupChange, std::nullopt)) {
    if (change->level.empty())
      ClosePopup();
    else if (!m_popup) {
      std::string error;
      MenuScreen::Host host;
      host.changeLevels = [](MenuScreen&, const LevelLinks::LevelChange&) {};
      host.playMovie = [](MenuScreen&, const std::string&, float) {};
      host.useMemoryCard = [](MenuScreen&, const LinkEvent&) {};
      m_popup = MenuScreen::Load(change->level, m_files, m_effectFiles, nullptr, change->before, language, std::move(host), {}, error);
      if (!m_popup)
        std::fprintf(stderr, "WARNING: %s cannot be opened: %s\n", change->level.c_str(), error.c_str());
      else
        m_popup->Update(0, {});
      m_isPopupNew = true;
    }
  }
  if (!m_popup)
    return;
  m_popup->ShareSaved(saved);
  m_popup->Update(seconds, {});
}

// The menu on top tells which buttons the finger presses.
LevelLinks::Buttons Menus::WithFinger(const LevelLinks::Buttons& buttons, const MenuFinger* finger) {
  const std::uint32_t now = m_screens.empty() ? 0 : m_screens.back()->Feel(finger), before = std::exchange(m_fingerHeld, now);
  return {buttons.pressed | (now & ~before), buttons.released | (before & ~now), buttons.held | now};
}

void Menus::Update(float seconds, const LevelLinks::Buttons& fromButtons, const MenuFinger* finger) {
  std::erase_if(m_closed, [](auto& closed) { return --closed.second < 0; });
  if (std::exchange(m_movieEnded, false) && !m_screens.empty()) {
    LinkTrigger trigger;
    trigger.kind = CauseKind::VideoStream;
    trigger.name = m_movieName;
    m_screens.back()->TellAll(trigger);
  }
  if (!StopsWorld() && !m_graphics)
    UpdatePopup(seconds);
  if (m_closedGraphics.first && --m_closedGraphics.second < 0)
    m_closedGraphics.first.reset();
  if (m_graphics) {
    if (!m_graphics->Update(seconds, fromButtons, finger)) {
      m_closedGraphics = {std::move(m_graphics), kFramesInFlight};
      m_isNew = true;
      if (Top() && Top()->Name() == kMainMenu && m_showedWorlds != HasWorlds()) { // the first world was imported, or the last one deleted
        Close(m_screens.size() - 1);
        Load(kMainMenu, "");
      }
    }
    return;
  }
  const LevelLinks::Buttons buttons = WithFinger(fromButtons, finger);
  if (IsPauseMenu() && (buttons.pressed & MenuButton::kX) != 0)
    return OpenGraphics();
  // Only the one on top feels the buttons, and those below stand still.
  if (!m_screens.empty()) {
    MenuScreen& top = *m_screens.back();
    top.ShareSaved(saved);
    for (auto& [event, time] : std::exchange(m_cardEvents, {})) {
      time -= seconds;
      if (time > 0) {
        m_cardEvents.emplace_back(std::move(event), time);
        continue;
      }
      const auto answer = m_savedGames.Handle(event.parameters, saved);
      top.ShareSaved(saved);
      if (!answer)
        continue;
      LinkTrigger trigger;
      trigger.kind = CauseKind::MemoryUnit;
      trigger.bits = answer->action;
      trigger.value = static_cast<int>(answer->result);
      top.TellAll(trigger);
      KeepSaved(top);
    }
    top.Update(seconds, buttons);
    KeepSaved(top);
  }
  for (const Request& request : std::exchange(m_requests, {}))
    Change(request);
}

void Menus::Draw(float seconds, bool everything) {
  if (m_graphics)
    return m_graphics->Draw(seconds);
  if (m_popup)
    m_popup->Draw(StopsWorld() ? 0 : seconds, everything || std::exchange(m_isPopupNew, false));
  const bool isNew = std::exchange(m_isNew, false);
  for (const auto& screen : m_screens)
    screen->Draw(seconds, everything || isNew);
}

} // namespace vexxed

#include "worlds_page.hpp"

#include "menu/mods_page.hpp"
#include "menu/page_words.hpp"
#include "video/flying_camera.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace vexxed {
namespace {

constexpr Words kNone{"There are no worlds yet. Import a mod with one on the page of the mods.",
                      "Il n'y a pas encore de monde. Importez un mod qui en a un sur la page des mods.",
                      "Es gibt noch keine Welten. Importiere eine Mod mit einer Welt auf der Seite der Mods.",
                      "A&uacute;n no hay mundos. Importa un mod que tenga uno en la p&aacute;gina de los mods.",
                      "Non ci sono ancora mondi. Importa una mod che ne ha uno nella pagina delle mod."};
constexpr Words kAsksToErase{"Press X again to erase what you have reached in %1.", "Appuyez encore sur X pour effacer votre progression dans %1.",
                             "Noch einmal X dr&uuml;cken, um deinen Fortschritt in %1 zu l&ouml;schen.", "Pulsa X otra vez para borrar tu progreso en %1.",
                             "Premi ancora X per cancellare i tuoi progressi in %1."};
constexpr Words kFinished{"You have all the hearts of this world!", "Vous avez tous les coeurs de ce monde !", "Du hast alle Herzen dieser Welt!",
                          "&iexcl;Tienes todos los corazones de este mundo!", "Hai tutti i cuori di questo mondo!"};
constexpr Words kUsual{"Your game in this world is saved on its own. The adventure stays as it is.",
                       "Votre partie dans ce monde est sauvegard&eacute;e &agrave; part. L'aventure reste telle quelle.",
                       "Dein Spiel in dieser Welt wird getrennt gespeichert. Das Abenteuer bleibt, wie es ist.",
                       "Tu partida en este mundo se guarda aparte. La aventura queda como est&aacute;.",
                       "La partita in questo mondo viene salvata a parte. L'avventura resta com'&egrave;."};
constexpr Words kBy{"by %1", "par %1", "von %1", "de %1", "di %1"};

} // namespace

void WorldsPage::Refresh() {
  const std::string level = m_focus < m_worlds.size() ? m_worlds[m_focus].level : "";
  m_worlds = m_host.find();
  m_found.clear();
  for (const CustomWorld& world : m_worlds)
    m_found.push_back(m_host.heartsIn(world));
  m_asksToErase = false;
  FocusOn(level);
}

void WorldsPage::FocusOn(const std::string& level) {
  const auto found = std::find_if(m_worlds.begin(), m_worlds.end(), [&](const CustomWorld& world) { return world.level == level; });
  m_focus = found == m_worlds.end() ? 0 : static_cast<std::size_t>(found - m_worlds.begin());
}

void WorldsPage::SetFocus(std::size_t row) {
  if (row >= RowCount())
    return;
  m_focus = row;
  m_asksToErase = false;
}

PortPageHappened WorldsPage::Update(float seconds, const LevelLinks::Buttons& buttons) {
  constexpr std::uint32_t kUp = MenuButton::kUp | MenuButton::kStickUp, kDown = MenuButton::kDown | MenuButton::kStickDown;
  PortPageHappened happened;
  const std::uint32_t felt = RepeatMenuButtons(seconds, buttons, m_repeatsIn), pressed = buttons.pressed;
  const bool wasAsked = std::exchange(m_asksToErase, m_asksToErase && pressed == 0);
  if ((pressed & MenuButton::kB) != 0) {
    happened.closed = !wasAsked; // or it only means: no
    happened.moved = wasAsked;
  } else if (m_worlds.empty()) {
    return happened;
  } else if ((felt & (kUp | kDown)) != 0) {
    m_focus = (m_focus + ((felt & kDown) != 0 ? 1 : RowCount() - 1)) % RowCount();
    happened.moved = true;
  } else if ((pressed & (MenuButton::kA | MenuButton::kStart)) != 0) {
    m_host.play(m_worlds[m_focus]);
    happened.changed = happened.closed = true;
  } else if ((pressed & MenuButton::kX) != 0) {
    if (wasAsked) {
      m_host.erase(m_worlds[m_focus]);
      Refresh();
    }
    m_asksToErase = !wasAsked;
    happened.changed = true;
  }
  return happened;
}

WorldsPage::Row WorldsPage::RowAt(std::size_t number) const {
  const CustomWorld& world = m_worlds[number];
  return {ToFontLetters(world.title), world.hearts.empty() ? "" : std::to_string(m_found[number]) + " / " + std::to_string(world.hearts.size())};
}

std::string WorldsPage::Explanation(int language, bool& isNote) const {
  isNote = m_asksToErase;
  if (m_worlds.empty())
    return Pick(kNone, language);
  const CustomWorld& world = m_worlds[m_focus];
  if (m_asksToErase)
    return Fill(Pick(kAsksToErase, language), {ToFontLetters(world.title)});
  if (!world.hearts.empty() && m_found[m_focus] == static_cast<int>(world.hearts.size()))
    return Pick(kFinished, language);
  std::string text = ToFontLetters(world.description);
  if (!world.author.empty())
    text += (text.empty() ? "" : " - ") + Fill(Pick(kBy, language), {ToFontLetters(world.author)});
  return text.empty() ? Pick(kUsual, language) : text;
}

std::string WorldsTitle(int language) { return Pick({"Worlds", "Mondes", "Welten", "Mundos", "Mondi"}, language); }
std::string EraseHint(int language) { return Pick({"Start over", "Recommencer", "Neu beginnen", "Empezar de cero", "Ricomincia"}, language); }

} // namespace vexxed

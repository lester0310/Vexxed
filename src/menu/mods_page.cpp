#include "menu/mods_page.hpp"

#include "menu/page_words.hpp"
#include "video/flying_camera.hpp"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <utility>

namespace vexxed {
namespace {

constexpr Words kOn{"On", "Oui", "An", "S&iacute;", "S&igrave;"}, kOff{"Off", "Non", "Aus", "No", "No"};
constexpr Words kImport[] = {{"Import a .zip file...", "Importer un fichier .zip...", ".zip-Datei importieren...", "Importar un archivo .zip...", "Importa un file .zip..."},
                             {"Import a folder...", "Importer un dossier...", "Ordner importieren...", "Importar una carpeta...", "Importa una cartella..."}};
constexpr Words kImporting{"Importing...", "Importation...", "Wird importiert...", "Importando...", "Importazione..."};
constexpr Words kAboutImport{"Adds models and textures that others have made. The game itself does not change.",
                             "Ajoute des mod&egrave;les et textures faits par d'autres. Le jeu lui-m&ecirc;me ne change pas.",
                             "F&uuml;gt Modelle und Texturen von anderen hinzu. Das Spiel selbst bleibt, wie es ist.",
                             "A&ntilde;ade modelos y texturas hechos por otros. El juego en s&iacute; no cambia.",
                             "Aggiunge modelli e texture fatti da altri. Il gioco stesso non cambia."};
constexpr Words kAboutCancel{"Press %1 to stop the import.", "Appuyez sur %1 pour arr&ecirc;ter.", "%1 dr&uuml;cken, um abzubrechen.", "Pulsa %1 para cancelar.",
                             "Premi %1 per annullare."};
constexpr Words kAsksToReplace{"%1 is there already. %2 replaces it, %3 keeps the old one.", "%1 existe d&eacute;j&agrave;. %2 le remplace, %3 garde l'ancien.",
                               "%1 gibt es schon. %2 ersetzt es, %3 beh&auml;lt das alte.", "%1 ya existe. %2 lo reemplaza, %3 conserva el anterior.",
                               "%1 esiste gi&agrave;. %2 lo sostituisce, %3 tiene quello vecchio."};
constexpr Words kAsksToDelete{"Press X again to delete %1 from this computer.", "Appuyez encore sur X pour supprimer %1 de cet ordinateur.",
                              "Noch einmal X dr&uuml;cken, um %1 von diesem Computer zu l&ouml;schen.", "Pulsa X otra vez para borrar %1 de este ordenador.",
                              "Premi ancora X per eliminare %1 da questo computer."};
constexpr Words kAdded{"%1 was added. It loads when the next level begins.", "%1 a &eacute;t&eacute; ajout&eacute;. Il sera charg&eacute; au prochain niveau.",
                       "%1 ist jetzt da. Es wird geladen, sobald der n&auml;chste Level beginnt.", "Se ha a&ntilde;adido %1. Se cargar&aacute; en el pr&oacute;ximo nivel.",
                       "%1 &egrave; stato aggiunto. Si carica all'inizio del prossimo livello."};
constexpr Words kBad{"%2 of its %3 files cannot be used.", "%2 de ses %3 fichiers sont inutilisables.", "%2 von %3 Dateien sind nicht verwendbar.",
                     "%2 de sus %3 archivos no sirven.", "%2 dei suoi %3 file non sono utilizzabili."};
constexpr Words kDeleted{"%1 was deleted.", "%1 a &eacute;t&eacute; supprim&eacute;.", "%1 wurde gel&ouml;scht.", "Se ha borrado %1.", "%1 &egrave; stato eliminato."};
constexpr Words kFailed{"This did not work: %1", "&Eacute;chec : %1", "Das hat nicht geklappt: %1", "No ha funcionado: %1", "Non ha funzionato: %1"};
constexpr Words kLater{"You will see the change when the next level begins.", "Le changement sera visible au prochain niveau.",
                       "Die &Auml;nderung ist zu sehen, sobald der n&auml;chste Level beginnt.", "Ver&aacute;s el cambio cuando empiece el pr&oacute;ximo nivel.",
                       "Vedrai il cambiamento all'inizio del prossimo livello."};
constexpr Words kBy{"by %1", "par %1", "von %1", "de %1", "di %1"};
constexpr Words kClash{"%1 also changes %2 in %3. The upper mod counts.", "%1 change aussi %2 dans %3. Le mod du haut compte.",
                       "%1 &auml;ndert auch %2 in %3. Die obere Mod z&auml;hlt.", "%1 tambi&eacute;n cambia %2 en %3. Cuenta el mod de arriba.",
                       "Anche %1 cambia %2 in %3. Conta la mod pi&ugrave; in alto."};
constexpr Words kLevelClash{"%1 also changes the level %2. Only one of them can count there.", "%1 change aussi le niveau %2. Un seul peut y compter.",
                            "%1 &auml;ndert auch das Level %2. Nur eine von beiden kann dort z&auml;hlen.",
                            "%1 tambi&eacute;n cambia el nivel %2. Solo uno puede contar ah&iacute;.",
                            "Anche %1 cambia il livello %2. Solo una pu&ograve; contare l&igrave;."};
constexpr Words kNothing{"Where two mods change the same thing, the upper one counts.", "Si deux mods changent la m&ecirc;me chose, celui du haut compte.",
                         "Wo zwei Mods dasselbe &auml;ndern, z&auml;hlt der obere.", "Si dos mods cambian lo mismo, cuenta el de arriba.",
                         "Se due mod cambiano la stessa cosa, conta quello pi&ugrave; in alto."};

// `other`: the mod that has not the focus. There is room for two lines.
std::string ClashText(const LevelClash& clash, const std::string& other, int language) {
  const auto shortened = [](const std::string& text) {
    constexpr std::size_t kLongest = 24;
    const std::string letters = ToFontLetters(text);
    return letters.size() > kLongest ? letters.substr(0, kLongest - 3) + "..." : letters;
  };
  const std::size_t start = clash.level.rfind('\\') + 1;
  const std::string level = shortened(clash.level.substr(start, clash.level.rfind('.') - start));
  return clash.object.empty() ? Fill(Pick(kLevelClash, language), {shortened(other), level})
                              : Fill(Pick(kClash, language), {shortened(other), shortened(clash.object), level});
}

} // namespace

std::string ToFontLetters(std::string_view text) {
  std::string out;
  for (std::size_t i = 0; i < text.size();) {
    const auto first = static_cast<std::uint8_t>(text[i++]);
    const int more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC0 ? 1 : 0;
    std::uint32_t letter = more == 0 ? first : first & (0x3Fu >> more);
    int read = 0;
    for (; read < more && i < text.size() && (text[i] & 0xC0) == 0x80; ++read)
      letter = letter << 6 | (static_cast<std::uint8_t>(text[i++]) & 0x3Fu);
    if (read < more)
      letter = '?';
    if (letter == 0x2019) // as many programs write '
      letter = '\'';
    out += letter >= ' ' && letter < 0x100 && (letter < 0x7F || letter > 0xA0) ? static_cast<char>(letter) : letter < ' ' ? ' ' : '?';
  }
  return out;
}

ModsPage::ModsPage(ModLibrary& library, Choose choose) : m_library(library), m_choose(std::move(choose)) {
  if (!m_library.IsImporting() && !m_library.Asks())
    m_library.Refresh(); // the player may have changed the folder
}

void ModsPage::SetFocus(std::size_t row) {
  if (row >= RowCount())
    return;
  m_focus = row;
  m_library.ForgetNews();
  m_hasChanged = false;
}

PortPageHappened ModsPage::Update(float seconds, const LevelLinks::Buttons& buttons) {
  constexpr std::uint32_t kUp = MenuButton::kUp | MenuButton::kStickUp, kDown = MenuButton::kDown | MenuButton::kStickDown,
                          kSides = MenuButton::kLeft | MenuButton::kStickLeft | MenuButton::kRight | MenuButton::kStickRight,
                          kChoose = MenuButton::kA | MenuButton::kStart;
  PortPageHappened happened;
  m_focus = std::min(m_focus, RowCount() - 1); // an import or the program may have changed the list
  const std::uint32_t felt = RepeatMenuButtons(seconds, buttons, m_repeatsIn), pressed = buttons.pressed;
  if (m_library.Asks()) { // nothing else until there is an answer
    if ((pressed & (kChoose | MenuButton::kB)) != 0) {
      m_library.Answer((pressed & kChoose) != 0);
      happened.changed = true;
    }
    return happened;
  }
  const bool wasAsked = std::exchange(m_asksToDelete, m_asksToDelete && pressed == 0);
  const std::size_t mod = m_focus - FirstMod();
  if ((pressed & MenuButton::kB) != 0) {
    happened.closed = !wasAsked; // or it only means: no
    happened.moved = wasAsked;
  } else if ((felt & (kUp | kDown)) != 0) {
    SetFocus((m_focus + ((felt & kDown) != 0 ? 1 : RowCount() - 1)) % RowCount());
    happened.moved = true;
  } else if (!IsOnMod()) {
    if ((pressed & kChoose) == 0)
      return happened;
    if (m_library.IsImporting())
      m_library.Cancel();
    else if (m_choose)
      m_choose(m_focus == 1);
    happened.changed = true;
  } else if ((pressed & MenuButton::kX) != 0) {
    if (wasAsked)
      m_library.Delete(mod);
    m_asksToDelete = !wasAsked;
    m_focus = std::min(m_focus, RowCount() - 1);
    happened.changed = true;
  } else if ((pressed & MenuButton::kY) != 0) {
    if (mod == 0)
      return happened;
    m_library.Strengthen(mod);
    --m_focus;
    happened.changed = m_hasChanged = true;
  } else if ((pressed & (kSides | kChoose)) != 0) {
    m_library.SetEnabled(mod, !m_library.Mods()[mod].enabled);
    happened.changed = m_hasChanged = true;
  }
  return happened;
}

ModsPage::Row ModsPage::RowAt(std::size_t number, int language) const {
  if (number < FirstMod()) {
    const bool isBusy = m_library.IsImporting();
    if (isBusy && number == 0)
      return {Pick(kImporting, language), std::to_string(m_library.Percent()) + "%", true};
    return {Pick(kImport[number], language), "", !isBusy};
  }
  const ModInfo& mod = m_library.Mods()[number - FirstMod()];
  return {ToFontLetters(mod.name), Pick(mod.enabled ? kOn : kOff, language), mod.enabled};
}

std::string ModsPage::Explanation(int language, bool& isNote) const {
  isNote = true;
  if (const std::string* const name = m_library.Asks())
    return Fill(Pick(kAsksToReplace, language), {ToFontLetters(*name), AcceptName(language), BackName(language)});
  if (m_asksToDelete)
    return Fill(Pick(kAsksToDelete, language), {ToFontLetters(m_library.Mods()[m_focus - FirstMod()].name)});
  if (m_library.IsImporting() && !IsOnMod())
    return Fill(Pick(kAboutCancel, language), {AcceptName(language)});
  const ModLibrary::News& news = m_library.Last();
  constexpr std::size_t kLongest = 36; // there is room for two lines
  std::string name = ToFontLetters(news.name);
  if (name.size() > kLongest)
    name = name.substr(0, kLongest - 3) + "...";
  switch (news.kind) {
    case ModLibrary::News::Kind::Added:
      return Fill(Pick(kAdded, language), {name}) +
             (news.bad == 0 ? "" : " " + Fill(Pick(kBad, language), {"", std::to_string(news.bad), std::to_string(news.files)}));
    case ModLibrary::News::Kind::Deleted: return Fill(Pick(kDeleted, language), {name}) + " " + Pick(kLater, language);
    case ModLibrary::News::Kind::Failed: return Fill(Pick(kFailed, language), {ToFontLetters(news.reason)});
    case ModLibrary::News::Kind::None: break;
  }
  if (m_hasChanged)
    return Pick(kLater, language);
  if (IsOnMod())
    for (const LevelClash& clash : m_library.Clashes())
      if (const std::size_t mod = m_focus - FirstMod(); clash.weaker == mod || clash.stronger == mod)
        return ClashText(clash, m_library.Mods()[clash.weaker == mod ? clash.stronger : clash.weaker].name, language);
  isNote = false;
  if (!IsOnMod())
    return Pick(kAboutImport, language);
  const ModInfo& mod = m_library.Mods()[m_focus - FirstMod()];
  std::string text = ToFontLetters(mod.description);
  if (!mod.author.empty())
    text += (text.empty() ? "" : " - ") + Fill(Pick(kBy, language), {ToFontLetters(mod.author)});
  return text.empty() ? Pick(kNothing, language) : text;
}

std::string ModsTitle(int language) { return Pick({"Mods", "Mods", "Mods", "Mods", "Mod"}, language); }
std::string DeleteHint(int language) { return Pick({"Delete", "Supprimer", "L&ouml;schen", "Borrar", "Elimina"}, language); }
std::string StrongerHint(int language) { return Pick({"Move up", "Monter", "Nach oben", "Subir", "Sposta su"}, language); }

} // namespace vexxed

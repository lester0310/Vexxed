#include "menu/help_page.hpp"

#include "menu/page_words.hpp"
#include "video/flying_camera.hpp"

#include <utility>

namespace vexxed {
namespace {

constexpr Words kOn{"On", "Oui", "An", "S&iacute;", "S&igrave;"}, kOff{"Off", "Non", "Aus", "No", "No"};
constexpr Words kVersion{"Version", "Version", "Version", "Versi&oacute;n", "Versione"};
constexpr Words kUpdates{"Look for updates", "Chercher les mises &agrave; jour", "Nach Updates suchen", "Buscar actualizaciones", "Cerca aggiornamenti"};
constexpr Words kSave{"Save logs...", "Enregistrer les journaux...", "Logs speichern...", "Guardar registros...", "Salva i log..."};
constexpr Words kShare{"Share logs...", "Partager les journaux...", "Logs teilen...", "Compartir registros...", "Condividi i log..."};
constexpr Words kOpen{"Open logs folder", "Ouvrir le dossier des journaux", "Log-Ordner &ouml;ffnen", "Abrir carpeta de registros", "Apri cartella dei log"};

constexpr Words kAboutVersion{"Press %1 to open the page with all versions.", "%1 ouvre la page avec toutes les versions.",
                              "%1 &ouml;ffnet die Seite mit allen Versionen.", "%1 abre la p&aacute;gina con todas las versiones.",
                              "%1 apre la pagina con tutte le versioni."};
constexpr Words kAboutVersionByTouch{"Tap it to open the page with all versions.", "Touchez pour ouvrir la page avec toutes les versions.",
                                     "Tippe darauf, um die Seite mit allen Versionen zu &ouml;ffnen.", "Toca para abrir la p&aacute;gina con todas las versiones.",
                                     "Tocca per aprire la pagina con tutte le versioni."};
constexpr Words kAboutUpdates{"Asks GitHub at each start if there is a new version, and tells you in the main menu. Nothing is downloaded.",
                              "Demande &agrave; GitHub &agrave; chaque d&eacute;marrage s'il y a une nouvelle version et l'indique au menu principal. Rien n'est t&eacute;l&eacute;charg&eacute;.",
                              "Fragt bei jedem Start GitHub nach einer neuen Version und sagt es im Hauptmen&uuml;. Nichts wird heruntergeladen.",
                              "Pregunta a GitHub en cada inicio si hay una versi&oacute;n nueva y lo dice en el men&uacute; principal. No descarga nada.",
                              "Chiede a GitHub a ogni avvio se c'&egrave; una nuova versione e lo dice nel menu principale. Non scarica nulla."};
constexpr Words kAboutSave{"Puts the logs of the last starts and crashes into one file for a bug report. Nothing is sent.",
                           "R&eacute;unit les journaux des derniers d&eacute;marrages et plantages dans un fichier pour un rapport de bug. Rien n'est envoy&eacute;.",
                           "Legt die Logs der letzten Starts und Abst&uuml;rze f&uuml;r eine Fehlermeldung in eine Datei. Nichts wird gesendet.",
                           "Re&uacute;ne los registros de los &uacute;ltimos inicios y fallos en un archivo para informar de un error. No se env&iacute;a nada.",
                           "Riunisce i log degli ultimi avvii e arresti in un file per segnalare un errore. Non viene inviato nulla."};
constexpr Words kAboutShare{"Saves the logs of the last starts and crashes in Downloads, and asks where to send them.",
                            "Enregistre les derniers journaux dans T&eacute;l&eacute;chargements et demande o&ugrave; les envoyer.",
                            "Speichert die letzten Logs in Downloads und fragt, wohin sie gehen sollen.",
                            "Guarda los &uacute;ltimos registros en Descargas y pregunta d&oacute;nde enviarlos.",
                            "Salva gli ultimi log in Download e chiede dove inviarli."};
constexpr Words kAboutOpen{"Shows the files of the last starts. Those of a crash begin with \"crash\".",
                           "Montre les fichiers des derniers d&eacute;marrages. Ceux d'un plantage commencent par \"crash\".",
                           "Zeigt die Dateien der letzten Starts. Die eines Absturzes beginnen mit \"crash\".",
                           "Muestra los archivos de los &uacute;ltimos inicios. Los de un fallo empiezan por \"crash\".",
                           "Mostra i file degli ultimi avvii. Quelli di un arresto iniziano con \"crash\"."};
constexpr Words kSaved{"The logs were saved.", "Les journaux sont enregistr&eacute;s.", "Die Logs sind gespeichert.", "Los registros se han guardado.", "I log sono stati salvati."};
constexpr Words kFailed{"The logs could not be saved there.", "Les journaux n'ont pas pu &ecirc;tre enregistr&eacute;s.", "Die Logs lie&szlig;en sich dort nicht speichern.",
                        "No se pudieron guardar los registros.", "Impossibile salvare i log."};
constexpr Words kNew{"New version: %1", "Nouvelle version : %1", "Neue Version: %1", "Versi&oacute;n nueva: %1", "Nuova versione: %1"};
constexpr Words kDownloads{"Open the download page", "Ouvrir la page", "Download-Seite &ouml;ffnen", "Abrir la p&aacute;gina de descarga", "Apri la pagina di download"};

} // namespace

HelpPage::HelpPage(Host host) : m_host(std::move(host)) {
  m_rows = {HelpRow::Version};
  if (m_host.looksForUpdates)
    m_rows.push_back(HelpRow::Updates);
  if (m_host.saveLogs)
    m_rows.push_back(HelpRow::SaveLogs);
  if (m_host.openLogs)
    m_rows.push_back(HelpRow::OpenLogs);
}

PortPageHappened HelpPage::Update(float seconds, const LevelLinks::Buttons& buttons) {
  constexpr std::uint32_t kUp = MenuButton::kUp | MenuButton::kStickUp, kDown = MenuButton::kDown | MenuButton::kStickDown,
                          kSides = MenuButton::kLeft | MenuButton::kStickLeft | MenuButton::kRight | MenuButton::kStickRight;
  PortPageHappened happened;
  const std::uint32_t felt = RepeatMenuButtons(seconds, buttons, m_repeatsIn);
  const bool accepts = (buttons.pressed & (MenuButton::kA | MenuButton::kStart)) != 0;
  if ((felt & MenuButton::kB) != 0) {
    happened.closed = true;
  } else if ((felt & (kUp | kDown)) != 0) {
    m_focus = (m_focus + ((felt & kDown) != 0 ? 1 : m_rows.size() - 1)) % m_rows.size();
    happened.moved = true;
  } else if (Focus() == HelpRow::Updates && (accepts || (felt & kSides) != 0)) {
    *m_host.looksForUpdates = !*m_host.looksForUpdates;
    happened.changed = true;
  } else if (accepts) {
    const auto& act = Focus() == HelpRow::Version ? m_host.openDownloads : Focus() == HelpRow::SaveLogs ? m_host.saveLogs : m_host.openLogs;
    if (act)
      act();
    happened.changed = true;
  }
  return happened;
}

std::string HelpPage::NameOf(HelpRow row, int language) const {
  switch (row) {
    case HelpRow::Version: return Pick(kVersion, language);
    case HelpRow::Updates: return Pick(kUpdates, language);
    case HelpRow::SaveLogs: return Pick(m_host.sharesLogs ? kShare : kSave, language);
    case HelpRow::OpenLogs: return Pick(kOpen, language);
  }
  return {};
}

std::string HelpPage::ValueOf(HelpRow row, int language) const {
  if (row == HelpRow::Version)
    return m_host.version;
  return row == HelpRow::Updates ? Pick(*m_host.looksForUpdates ? kOn : kOff, language) : std::string();
}

std::string HelpPage::Explanation(int language, bool& isNote) const {
  switch (Focus()) {
    case HelpRow::Version: {
      const std::string newer = m_host.newerVersion ? m_host.newerVersion() : std::string();
      isNote = !newer.empty();
      const std::string about = usesTouch ? Pick(kAboutVersionByTouch, language) : Fill(Pick(kAboutVersion, language), {AcceptName(language)});
      return isNote ? NewVersionText(newer, language) + ". " + about : about;
    }
    case HelpRow::Updates: return Pick(kAboutUpdates, language);
    case HelpRow::SaveLogs: {
      const Saving saving = m_host.saving ? m_host.saving() : Saving::No;
      isNote = saving == Saving::Done || saving == Saving::Failed;
      return Pick(saving == Saving::Done ? kSaved : saving == Saving::Failed ? kFailed : m_host.sharesLogs ? kAboutShare : kAboutSave, language);
    }
    case HelpRow::OpenLogs: return Pick(kAboutOpen, language);
  }
  return {};
}

std::string HelpTitle(int language) { return Pick({"Help", "Aide", "Hilfe", "Ayuda", "Aiuto"}, language); }
std::string NewVersionText(const std::string& version, int language) { return Fill(Pick(kNew, language), {version}); }
std::string OpenDownloadsText(int language) { return Pick(kDownloads, language); }

} // namespace vexxed

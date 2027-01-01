#include "disc_page.hpp"

#include "menu/page_words.hpp"
#include "video/flying_camera.hpp"

namespace vexxed {

PortPageHappened UpdateDiscPage(const LevelLinks::Buttons& buttons) {
  PortPageHappened happened;
  happened.changed = (buttons.pressed & (MenuButton::kA | MenuButton::kStart)) != 0;
  happened.closed = happened.changed || (buttons.pressed & MenuButton::kB) != 0;
  return happened;
}

std::string DiscName(int language) {
  return Pick({"Change disc", "Changer de disque", "Disc wechseln", "Cambiar de disco", "Cambia disco"}, language);
}
std::string DiscExplanation(int language) {
  return Fill(Pick({"Press %1 to play another version of Vexx. Your copy is replaced only once the new one is complete. Saved games stay, but progress since the last save is lost.",
                    "Appuyez sur %1 pour jouer &agrave; une autre version de Vexx. La copie n'est remplac&eacute;e qu'une fois la nouvelle compl&egrave;te. Les sauvegardes restent, mais la progression non sauvegard&eacute;e est perdue.",
                    "%1 dr&uuml;cken, um eine andere Version von Vexx zu spielen. Die Kopie wird erst ersetzt, wenn die neue vollst&auml;ndig ist. Spielst&auml;nde bleiben, Nicht Gespeichertes geht verloren.",
                    "Pulsa %1 para jugar otra versi&oacute;n de Vexx. La copia solo se sustituye cuando la nueva est&eacute; completa. Las partidas se quedan, pero se pierde el progreso sin guardar.",
                    "Premi %1 per giocare un'altra versione di Vexx. La copia viene sostituita solo quando la nuova &egrave; completa. I salvataggi restano, ma i progressi non salvati andranno persi."},
                   language),
              {AcceptName(language)});
}

} // namespace vexxed

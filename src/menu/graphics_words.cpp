// The words of the page with the graphics settings, in the five languages of the game. The disc has none of them.
// Letters beyond ASCII are written as in the game's own files of texts, see TranslateEscapeSequences.
#include "graphics_page.hpp"

#include "files/game_text.hpp"

namespace vexxed {
namespace {

struct Words {
  const char *english, *french, *german, *spanish, *italian;
};

std::string Pick(const Words& words, int language) {
  const char* const text = language == 3 ? words.french : language == 4 ? words.german : language == 6 ? words.spanish : language == 7 ? words.italian : words.english;
  return TranslateEscapeSequences(text);
}

struct RowWords {
  Words name, explanation;
};

// In the order of GraphicsRow
constexpr RowWords kRows[] = {
    {{"Quality", "Qualit&eacute;", "Qualit&auml;t", "Calidad", "Qualit&agrave;"},
     {"Sets resolution, edges, textures, shadows and distance together.", "R&egrave;gle ensemble r&eacute;solution, contours, textures, ombres et distance.",
      "Stellt Aufl&ouml;sung, Kanten, Texturen, Schatten und Entfernung zusammen ein.", "Ajusta a la vez resoluci&oacute;n, bordes, texturas, sombras y distancia.",
      "Imposta insieme risoluzione, bordi, texture, ombre e distanza."}},
    {{"Fullscreen", "Plein &eacute;cran", "Vollbild", "Pantalla completa", "Schermo intero"},
     {"Fills the whole screen.", "Remplit tout l'&eacute;cran.", "F&uuml;llt den ganzen Bildschirm.", "Ocupa toda la pantalla.", "Riempie tutto lo schermo."}},
    {{"Window size", "Taille de fen&ecirc;tre", "Fenstergr&ouml;&szlig;e", "Tama&ntilde;o de ventana", "Dimensione finestra"},
     {"Only while the game is in a window.", "Seulement quand le jeu est dans une fen&ecirc;tre.", "Nur solange das Spiel in einem Fenster ist.",
      "Solo mientras el juego est&aacute; en una ventana.", "Solo quando il gioco &egrave; in una finestra."}},
    {{"Picture shape", "Format d'image", "Bildformat", "Formato de imagen", "Formato immagine"},
     {"Automatic fills the window. The others keep their shape, with black bars. 4:3 is as in the original.",
      "Automatique remplit la fen&ecirc;tre. Les autres gardent leur format, avec des bandes noires. 4:3 est comme l'original.",
      "Automatisch f&uuml;llt das Fenster. Die anderen behalten ihr Format, mit schwarzen Balken. 4:3 ist wie im Original.",
      "Autom&aacute;tico llena la ventana. Los dem&aacute;s mantienen su formato, con franjas negras. 4:3 es como el original.",
      "Automatico riempie la finestra. Gli altri mantengono il formato, con bande nere. 4:3 &egrave; come l'originale."}},
    {{"Resolution", "R&eacute;solution", "Aufl&ouml;sung", "Resoluci&oacute;n", "Risoluzione"},
     {"Lines that are drawn. More than the window has makes the picture smoother.", "Lignes dessin&eacute;es. Plus que la fen&ecirc;tre n'en a, l'image est plus lisse.",
      "Gezeichnete Zeilen. Mehr als das Fenster hat, macht das Bild glatter.", "L&iacute;neas dibujadas. M&aacute;s que las de la ventana suavizan la imagen.",
      "Linee disegnate. Pi&ugrave; di quelle della finestra ammorbidiscono l'immagine."}},
    {{"Frame rate limit", "Limite d'images", "Bildratengrenze", "L&iacute;mite de im&aacute;genes", "Limite fotogrammi"},
     {"The most pictures in a second. The game runs equally fast with all of them.", "Images par seconde au plus. La vitesse du jeu reste la m&ecirc;me.",
      "H&ouml;chstens so viele Bilder pro Sekunde. Das Spiel l&auml;uft gleich schnell.", "M&aacute;ximo de im&aacute;genes por segundo. La velocidad del juego no cambia.",
      "Fotogrammi al secondo al massimo. La velocit&agrave; del gioco non cambia."}},
    {{"V-Sync", "V-Sync", "V-Sync", "V-Sync", "V-Sync"},
     {"Waits for the screen, so that the picture never tears.", "Attend l'&eacute;cran, pour que l'image ne se d&eacute;chire pas.",
      "Wartet auf den Bildschirm, damit das Bild nicht zerrei&szlig;t.", "Espera a la pantalla para que la imagen no se corte.",
      "Aspetta lo schermo, cos&igrave; l'immagine non si spezza."}},
    {{"Anti-aliasing", "Anticr&eacute;nelage", "Kantengl&auml;ttung", "Antialiasing", "Antialiasing"},
     {"Smooth edges of models.", "Contours lisses des mod&egrave;les.", "Glatte Kanten der Modelle.", "Bordes suaves en los modelos.", "Bordi lisci dei modelli."}},
    {{"Texture filter", "Filtre des textures", "Texturfilter", "Filtro de texturas", "Filtro texture"},
     {"Sharper ground and walls when seen from the side.", "Sols et murs plus nets vus de c&ocirc;t&eacute;.", "Sch&auml;rfere B&ouml;den und W&auml;nde bei schr&auml;gem Blick.",
      "Suelos y paredes m&aacute;s n&iacute;tidos vistos de lado.", "Pavimenti e pareti pi&ugrave; nitidi visti di lato."}},
    {{"Shadow quality", "Qualit&eacute; des ombres", "Schattenqualit&auml;t", "Calidad de sombras", "Qualit&agrave; ombre"},
     {"How sharp Vexx's shadow is.", "Nettet&eacute; de l'ombre de Vexx.", "Wie scharf der Schatten von Vexx ist.", "Nitidez de la sombra de Vexx.", "Nitidezza dell'ombra di Vexx."}},
    {{"Detail distance", "Distance des d&eacute;tails", "Detailentfernung", "Distancia de detalle", "Distanza dettagli"},
     {"How far away creatures still move.", "Jusqu'o&ugrave; les cr&eacute;atures bougent encore.", "Bis zu welcher Entfernung sich Wesen noch bewegen.",
      "Hasta d&oacute;nde se mueven las criaturas.", "Fino a che distanza le creature si muovono."}},
    {{"Field of view", "Champ de vision", "Sichtfeld", "Campo de visi&oacute;n", "Campo visivo"},
     {"Degrees from the top to the bottom of the picture. The original has 60.", "Degr&eacute;s de haut en bas de l'image. L'original a 60.",
      "Grad von oben bis unten im Bild. Das Original hat 60.", "Grados de arriba abajo de la imagen. El original tiene 60.",
      "Gradi dall'alto al basso dell'immagine. L'originale ha 60."}},
    {{"Brightness", "Luminosit&eacute;", "Helligkeit", "Brillo", "Luminosit&agrave;"},
     {"Of the whole picture.", "De toute l'image.", "Des ganzen Bildes.", "De toda la imagen.", "Di tutta l'immagine."}},
    {{"Bloom", "Halo lumineux", "Bloom", "Resplandor", "Bloom"},
     {"Soft glow around bright areas.", "Lueur douce autour des zones claires.", "Weicher Schein um helle Stellen.", "Brillo suave en las zonas claras.", "Bagliore morbido sulle zone chiare."}},
    {{"Motion blur", "Flou", "Unsch&auml;rfe", "Desenfoque", "Sfocatura"},
     {"The blur and the traces of a few moments.", "Le flou et les tra&icirc;n&eacute;es de quelques moments.", "Die Unsch&auml;rfe und die Spuren in manchen Momenten.",
      "El desenfoque y las estelas de algunos momentos.", "La sfocatura e le scie di alcuni momenti."}},
    {{"Turning reflections", "Reflets tournants", "Drehende Spiegelung", "Reflejos giratorios", "Riflessi rotanti"},
     {"Reflections turn with objects and characters. In the original they stand still.",
      "Les reflets tournent avec les objets et les personnages. Dans l'original, ils sont fixes.",
      "Spiegelungen drehen sich mit Objekten und Figuren. Im Original stehen sie still.",
      "Los reflejos giran con los objetos y personajes. En el original no se mueven.",
      "I riflessi ruotano con oggetti e personaggi. Nell'originale restano fermi."}},
    {{"Lava glow", "Lueur de lave", "Lavaschein", "Brillo de lava", "Bagliore di lava"},
     {"Lava and fire close by light up Vexx. The original does not do this.", "La lave et le feu proches &eacute;clairent Vexx. Pas dans l'original.",
      "Nahe Lava und Feuer beleuchten Vexx. Nicht im Original.", "La lava y el fuego cercanos iluminan a Vexx. En el original no.",
      "Lava e fuoco vicini illuminano Vexx. Nell'originale no."}},
    {{"Screen shake", "Secousses", "Bildwackeln", "Temblor de pantalla", "Scosse schermo"},
     {"How strongly the picture shakes, for example after a heavy fall.", "Force des secousses, par exemple apr&egrave;s une lourde chute.",
      "Wie stark das Bild wackelt, zum Beispiel nach einem schweren Fall.", "Fuerza del temblor, por ejemplo tras una ca&iacute;da pesada.",
      "Forza delle scosse, per esempio dopo una caduta pesante."}},
    {{"Show frame rate", "Afficher images/s", "Bildrate zeigen", "Mostrar im&aacute;genes/s", "Mostra fotogrammi/s"},
     {"In the top left corner.", "En haut &agrave; gauche.", "Oben links.", "Arriba a la izquierda.", "In alto a sinistra."}},
    {{"Graphics system", "Syst&egrave;me graphique", "Grafiksystem", "Sistema gr&aacute;fico", "Sistema grafico"},
     {"What the computer draws with. Change it only if there are problems.", "Ce qui dessine sur l'ordinateur. &Agrave; changer seulement en cas de probl&egrave;me.",
      "Womit der Computer zeichnet. Nur bei Problemen &auml;ndern.", "Con qu&eacute; dibuja el ordenador. C&aacute;mbialo solo si hay problemas.",
      "Con cosa disegna il computer. Cambialo solo in caso di problemi."}},
    {{"Defaults", "Par d&eacute;faut", "Standard", "Predeterminado", "Predefiniti"},
     {"Brings back the usual graphics settings.", "R&eacute;tablit les r&eacute;glages habituels.", "Stellt die &uuml;blichen Einstellungen wieder her.",
      "Restaura los ajustes habituales.", "Ripristina le impostazioni consuete."}},
};
static_assert(std::size(kRows) == static_cast<std::size_t>(GraphicsRow::Defaults) + 1);

constexpr Words kOff{"Off", "Non", "Aus", "No", "No"}, kOn{"On", "Oui", "An", "S&iacute;", "S&igrave;"};
constexpr Words kAutomatic{"Automatic", "Automatique", "Automatisch", "Autom&aacute;tico", "Automatico"};
constexpr Words kQualityNames[] = {{"Original", "Original", "Original", "Original", "Originale"},
                                   {"Low", "Basse", "Niedrig", "Baja", "Bassa"},
                                   {"Medium", "Moyenne", "Mittel", "Media", "Media"},
                                   {"High", "Haute", "Hoch", "Alta", "Alta"},
                                   {"Ultra", "Ultra", "Ultra", "Ultra", "Ultra"},
                                   {"Custom", "Personnalis&eacute;e", "Eigene", "Personalizada", "Personale"}};
constexpr Words kDistances[] = {{"Normal", "Normale", "Normal", "Normal", "Normale"}, {"Far", "Loin", "Weit", "Lejos", "Lontano"}, {"Everything", "Tout", "Alles", "Todo", "Tutto"}};
constexpr Words kNumbers[] = {kOff, kOn, {"Details", "D&eacute;tails", "Details", "Detalles", "Dettagli"}};
constexpr Words kBloomNames[] = {kOff, {"Low", "Basse", "Niedrig", "Bajo", "Basso"}, {"High", "Haute", "Hoch", "Alto", "Alto"}};

std::string SystemName(const std::string& system, int language) {
  constexpr const char* kNames[][2] = {{"d3d11", "Direct3D 11"}, {"d3d12", "Direct3D 12"}, {"metal", "Metal"}, {"vulkan", "Vulkan"}, {"opengl", "OpenGL"}, {"opengles", "OpenGL ES"}};
  for (const auto& [name, shown] : kNames)
    if (system == name)
      return shown;
  return Pick(kAutomatic, language);
}

} // namespace

std::string NameOf(GraphicsRow row, int language) { return Pick(kRows[static_cast<std::size_t>(row)].name, language); }
std::string ExplanationOf(GraphicsRow row, int language) { return Pick(kRows[static_cast<std::size_t>(row)].explanation, language); }
std::string NewStartNote(int language) {
  return Pick({"Works after the next start.", "Prend effet au prochain d&eacute;marrage.", "Gilt ab dem n&auml;chsten Start.", "Funciona tras reiniciar.", "Vale dal prossimo avvio."}, language);
}
std::string SettingsTitle(int language) { return Pick({"Settings", "Configuration", "Einstellungen", "Configurar", "Configura"}, language); }
std::string PageTitle(int language) { return Pick({"Graphics", "Graphismes", "Grafik", "Gr&aacute;ficos", "Grafica"}, language); }

std::string GraphicsPage::ValueOf(GraphicsRow row, int language) const {
  const GraphicsSettings& now = m_settings;
  const auto times = [&](int samples) { return samples == 1 ? Pick(kOff, language) : std::to_string(samples) + "x"; };
  switch (row) {
    case GraphicsRow::Quality: return Pick(kQualityNames[FindQuality(now).value_or(kQualities.size())], language);
    case GraphicsRow::Window: return std::to_string(now.windowWidth) + " x " + std::to_string(now.windowHeight);
    case GraphicsRow::Shape: {
      constexpr std::array<const char*, kShapes.size()> kNames{"", "4:3", "3:2", "16:10", "16:9", "21:9", "32:9"};
      return now.shape == 0 ? Pick(kAutomatic, language) : kNames[static_cast<std::size_t>(now.shape)];
    }
    case GraphicsRow::Lines: return now.lines == 0 ? Pick(kAutomatic, language) : now.lines == 2160 ? "2160 (4K)" : std::to_string(now.lines);
    case GraphicsRow::Limit: return now.mostFrames == 0 ? Pick(kOff, language) : std::to_string(now.mostFrames);
    case GraphicsRow::Edges: return times(now.edgeSamples);
    case GraphicsRow::Textures: return times(now.textureSamples);
    case GraphicsRow::Shadows:
      return Pick(kQualityNames[now.shadowLines <= 240 ? 0 : now.shadowLines <= 480 ? 2 : now.shadowLines <= 960 ? 3 : 4], language);
    case GraphicsRow::Distance: return Pick(kDistances[now.moveDistance <= 70 ? 0 : now.moveDistance <= 140 ? 1 : 2], language);
    case GraphicsRow::Field: return std::to_string(now.fieldOfView);
    case GraphicsRow::Brightness: return std::to_string(now.brightness) + "%";
    case GraphicsRow::Bloom: return Pick(kBloomNames[now.bloom], language);
    case GraphicsRow::Shake: return now.shake == 0 ? Pick(kOff, language) : std::to_string(now.shake) + "%";
    case GraphicsRow::Numbers: return Pick(kNumbers[now.shownNumbers], language);
    case GraphicsRow::System: return SystemName(now.system, language);
    case GraphicsRow::Defaults: return {};
    default: return Pick(Get(row) != 0 ? kOn : kOff, language);
  }
}

} // namespace vexxed

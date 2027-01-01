#include "port_pages.hpp"

#include "menu/page_words.hpp"
#include "video/flying_camera.hpp"

#include <algorithm>
#include <limits>

namespace vexxed {
namespace {

constexpr Words kOff{"Off", "Non", "Aus", "No", "No"}, kOn{"On", "Oui", "An", "S&iacute;", "S&igrave;"};
constexpr Words kLayouts[] = {{"GameCube", "GameCube", "GameCube", "GameCube", "GameCube"},
                              {"Modern", "Moderne", "Modern", "Moderno", "Moderno"}};

constexpr Words kTouch[] = {{"Automatic", "Automatique", "Automatisch", "Autom&aacute;tico", "Automatico"},
                            {"Always", "Toujours", "Immer", "Siempre", "Sempre"},
                            {"Off", "Non", "Aus", "No", "No"}};

struct RowWords {
  Words name, explanation;
};

constexpr RowWords kControlRows[] = {
    {{"Camera speed", "Vitesse cam&eacute;ra", "Kameratempo", "Velocidad c&aacute;mara", "Velocit&agrave; camera"},
     {"Stick and mouse camera turn speed.", "Vitesse de rotation de la cam&eacute;ra.", "Drehtempo von Stick und Maus.",
      "Velocidad de giro de la c&aacute;mara.", "Velocit&agrave; di rotazione della camera."}},
    {{"Invert camera X", "Inverser cam&eacute;ra X", "Kamera X umkehren", "Invertir c&aacute;mara X", "Inverti camera X"},
     {"Reverses left and right camera turning.", "Inverse la rotation gauche/droite.", "Dreht Links und Rechts um.",
      "Invierte el giro izquierda y derecha.", "Inverte la rotazione destra/sinistra."}},
    {{"Invert camera Y", "Inverser cam&eacute;ra Y", "Kamera Y umkehren", "Invertir c&aacute;mara Y", "Inverti camera Y"},
     {"Reverses up and down camera turning.", "Inverse la rotation haut/bas.", "Dreht Oben und Unten um.",
      "Invierte el giro arriba y abajo.", "Inverte la rotazione alto/basso."}},
    {{"Stick speed", "Vitesse du stick", "Stick-Tempo", "Velocidad stick", "Velocit&agrave; stick"},
     {"How fast the right stick turns the camera.", "Vitesse de la cam&eacute;ra avec le stick droit.", "Wie schnell der rechte Stick die Kamera dreht.",
      "Velocidad de la c&aacute;mara con el stick derecho.", "Velocit&agrave; della camera con lo stick destro."}},
    {{"Invert stick X", "Inverser stick X", "Stick X umkehren", "Invertir stick X", "Inverti stick X"},
     {"Reverses left and right of the right stick.", "Inverse gauche et droite du stick droit.", "Dreht Links und Rechts des rechten Sticks um.",
      "Invierte izquierda y derecha del stick derecho.", "Inverte destra e sinistra dello stick destro."}},
    {{"Invert stick Y", "Inverser stick Y", "Stick Y umkehren", "Invertir stick Y", "Inverti stick Y"},
     {"Reverses up and down of the right stick.", "Inverse haut et bas du stick droit.", "Dreht Oben und Unten des rechten Sticks um.",
      "Invierte arriba y abajo del stick derecho.", "Inverte alto e basso dello stick destro."}},
    {{"Mouse speed", "Vitesse souris", "Maustempo", "Velocidad rat&oacute;n", "Velocit&agrave; mouse"},
     {"How fast the mouse turns the camera.", "Vitesse de la cam&eacute;ra avec la souris.", "Wie schnell die Maus die Kamera dreht.",
      "Velocidad de la c&aacute;mara con el rat&oacute;n.", "Velocit&agrave; della camera con il mouse."}},
    {{"Invert mouse X", "Inverser souris X", "Maus X umkehren", "Invertir rat&oacute;n X", "Inverti mouse X"},
     {"Reverses left and right of the mouse.", "Inverse gauche et droite de la souris.", "Dreht Links und Rechts der Maus um.",
      "Invierte izquierda y derecha del rat&oacute;n.", "Inverte destra e sinistra del mouse."}},
    {{"Invert mouse Y", "Inverser souris Y", "Maus Y umkehren", "Invertir rat&oacute;n Y", "Inverti mouse Y"},
     {"Reverses up and down of the mouse.", "Inverse haut et bas de la souris.", "Dreht Oben und Unten der Maus um.",
      "Invierte arriba y abajo del rat&oacute;n.", "Inverte alto e basso del mouse."}},
    {{"Stick deadzone", "Zone morte", "Stick-Totzone", "Zona muerta", "Zona morta"},
     {"Ignores small movements near the center.", "Ignore les petits mouvements au centre.", "Ignoriert kleine Bewegungen in der Mitte.",
      "Ignora movimientos peque&ntilde;os en el centro.", "Ignora piccoli movimenti al centro."}},
    {{"Rumble", "Vibrations", "Vibration", "Vibraci&oacute;n", "Vibrazione"},
     {"Allows controller vibration.", "Autorise les vibrations de la manette.", "Erlaubt Controller-Vibration.",
      "Permite la vibraci&oacute;n del mando.", "Consente la vibrazione del controller."}},
    {{"Button layout", "Disposition", "Tastenbelegung", "Botones", "Pulsanti"},
     {"GameCube: A jump, B attack. Modern: A jump, X attack, B/L crouch.", "GameCube: A saut, B attaque. Moderne: A saut, X attaque, B/L baisser.",
      "GameCube: A Sprung, B Angriff. Modern: A Sprung, X Angriff, B/L ducken.", "GameCube: A salto, B ataque. Moderno: A salto, X ataque, B/L agacharse.",
      "GameCube: A salto, B attacco. Moderno: A salto, X attacco, B/L abbassarsi."}},
    {{"Touch buttons", "Boutons tactiles", "Touch-Tasten", "Botones t&aacute;ctiles", "Pulsanti touch"},
     {"Automatic hides them when you use a controller. Off needs a controller.", "Automatique les cache avec une manette. Non exige une manette.",
      "Automatisch: mit Controller unsichtbar. Aus geht nur mit Controller.", "Autom&aacute;tico los oculta al usar un mando. No exige un mando.",
      "Automatico li nasconde con un controller. No richiede un controller."}},
    {{"Touch button size", "Taille des boutons", "Tastengr&ouml;&szlig;e", "Tama&ntilde;o de botones", "Dimensione pulsanti"},
     {"How large the buttons for playing Vexx are.", "Taille des boutons pour jouer.", "Gr&ouml;&szlig;e der Tasten im Spiel.",
      "Tama&ntilde;o de los botones al jugar.", "Dimensione dei pulsanti di gioco."}},
    {{"Touch button opacity", "Opacit&eacute; des boutons", "Tasten-Deckkraft", "Opacidad de botones", "Opacit&agrave; pulsanti"},
     {"How strongly the buttons cover the game.", "Visibilit&eacute; des boutons sur le jeu.", "Wie stark die Tasten das Spiel verdecken.",
      "Cu&aacute;nto cubren el juego los botones.", "Quanto i pulsanti coprono il gioco."}},
    {{"Touch vibration", "Vibration tactile", "Touch-Vibration", "Vibraci&oacute;n t&aacute;ctil", "Vibrazione touch"},
     {"The phone vibrates when a button is pressed.", "Le t&eacute;l&eacute;phone vibre quand on appuie.", "Das Telefon vibriert beim Dr&uuml;cken.",
      "El tel&eacute;fono vibra al pulsar.", "Il telefono vibra alla pressione."}},
    {{"Jump key", "Touche saut", "Sprung-Taste", "Tecla salto", "Tasto salto"},
     {"Keyboard or mouse button to jump.", "Touche pour sauter.", "Taste zum Springen.", "Tecla para saltar.", "Tasto per saltare."}},
    {{"Attack / swim key", "Attaque / nage", "Angriff / Schwimmen", "Ataque / nadar", "Attacco / nuoto"},
     {"Keyboard or mouse button to attack and swim.", "Touche pour attaquer et nager.", "Taste f&uuml;r Angriff und Schwimmen.", "Tecla para atacar y nadar.", "Tasto per attaccare e nuotare."}},
    {{"Crouch / dive key", "Baisser / plonger", "Ducken / Tauchen", "Agachar / bucear", "Abbassarsi / tuffo"},
     {"Keyboard or mouse button to crouch and dive.", "Touche pour se baisser et plonger.", "Taste f&uuml;r Ducken und Tauchen.", "Tecla para agacharse y bucear.", "Tasto per abbassarsi e immergersi."}},
    {{"Talon power key", "Pouvoir griffes", "Krallen-Taste", "Tecla garras", "Tasto artigli"},
     {"Keyboard or mouse button to ignite claws.", "Touche pour enflammer les griffes.", "Taste f&uuml;r Krallenkraft.", "Tecla para encender las garras.", "Tasto per attivare gli artigli."}},
    {{"Look key", "Regarder", "Umsehen-Taste", "Tecla mirar", "Tasto guarda"},
     {"Keyboard or mouse button for first-person look.", "Touche pour la vue subjective.", "Taste f&uuml;r Ich-Ansicht.", "Tecla para vista en primera persona.", "Tasto per prima persona."}},
    {{"Camera behind key", "Cam&eacute;ra derri&egrave;re", "Kamera zentrieren", "C&aacute;mara detr&aacute;s", "Camera dietro"},
     {"Centers the camera behind Vexx.", "Centre la cam&eacute;ra derri&egrave;re Vexx.", "Zentriert die Kamera hinter Vexx.", "Centra la c&aacute;mara detr&aacute;s de Vexx.", "Centra la camera dietro Vexx."}},
    {{"Reset key", "R&eacute;initialiser", "Zur&uuml;cksetzen", "Reiniciar", "Ripristina"},
     {"Resets Vexx or the camera to the start.", "Replace Vexx ou la cam&eacute;ra au d&eacute;part.", "Setzt Vexx oder Kamera zur&uuml;ck.", "Vuelve al inicio.", "Riporta all'inizio."}},
    {{"Fly toggle key", "Touche vol", "Flug-Taste", "Tecla vuelo", "Tasto volo"},
     {"Toggles fly mode when the cheat is enabled.", "Active le vol quand le code est actif.", "Schaltet Fliegen ein/aus (mit Cheat).", "Alterna el vuelo con el truco activo.", "Attiva/disattiva volo (con trucco)."}},
    {{"Defaults", "Par d&eacute;faut", "Standard", "Predeterminado", "Predefiniti"},
     {"Brings back the usual settings of this page.", "R&eacute;tablit les r&eacute;glages habituels de cette page.",
      "Stellt die &uuml;blichen Einstellungen dieser Seite wieder her.", "Restaura los ajustes habituales de esta p&aacute;gina.",
      "Ripristina le impostazioni consuete di questa pagina."}},
};

constexpr RowWords kCheatRows[] = {
    {{"God mode", "Invincible", "Gottmodus", "Modo dios", "Invincibile"},
     {"Enemies, fire and lava do no harm. Falls and crushing do.", "Ennemis, feu et lave sans effet. Pas les chutes.", "Gegner, Feuer und Lava schaden nicht. St&uuml;rze schon.",
      "Enemigos, fuego y lava no hieren. Las ca&iacute;das s&iacute;.", "Nemici, fuoco e lava innocui. Le cadute no."}},
    {{"Fly mode (%1)", "Vol (%1)", "Flugmodus (%1)", "Volar (%1)", "Volo (%1)"},
     {"Unlocks the hidden fly cheat. Press %1 while playing.", "D&eacute;bloque le vol cach&eacute;. %1 en jeu.",
      "Aktiviert den Flug-Cheat. Im Spiel %1 dr&uuml;cken.", "Activa el vuelo oculto. Pulsa %1 al jugar.",
      "Attiva il volo segreto. Premi %1 in gioco."}},
    {{"Freeze enemies", "Ennemis fig&eacute;s", "Gegner einfrieren", "Enemigos quietos", "Nemici fermi"},
     {"Creatures stand idle and do not attack.", "Les cr&eacute;atures restent immobiles.", "Kreaturen stehen still und greifen nicht an.",
      "Las criaturas no se mueven ni atacan.", "Le creature restano ferme."}},
    {{"Infinite power", "Pouvoir infini", "Unendliche Kraft", "Poder infinito", "Potere infinito"},
     {"Keeps the talon power bar full.", "Garde la barre de pouvoir pleine.", "H&auml;lt die Krallenkraft immer voll.",
      "Mantiene la barra de poder llena.", "Mantiene la barra potere piena."}},
    {{"Level select", "Choix du niveau", "Levelauswahl", "Elegir nivel", "Scegli livello"},
     {"Left/Right chooses a level. Press %1 to jump straight there.", "Gauche/Droite choisit un niveau. %1 pour y aller.",
      "Links/Rechts w&auml;hlt ein Level. %1 startet es sofort.", "Izquierda/Derecha elige nivel. %1 para ir directo.",
      "Sinistra/Destra sceglie il livello. %1 per avviarlo."}},
    {{"Disable all", "Tout d&eacute;sactiver", "Alle aus", "Desactivar todo", "Disattiva tutto"},
     {"Turns every cheat off.", "D&eacute;sactive tous les codes.", "Schaltet alle Cheats aus.", "Desactiva todos los trucos.",
      "Disattiva tutti i trucchi."}},
};

// While fingers play, there are no keys to name.
constexpr RowWords kFlyByTouch = {{"Fly mode", "Vol", "Flugmodus", "Volar", "Volo"},
    {"Shows a button with wings while playing. Tap it to fly or land.", "Affiche en jeu un bouton avec des ailes, pour voler ou atterrir.",
     "Zeigt im Spiel einen Knopf mit Fl&uuml;geln, zum Fliegen und Landen.", "Muestra al jugar un bot&oacute;n con alas, para volar o aterrizar.",
     "Mostra in gioco un pulsante con le ali, per volare o atterrare."}};
constexpr Words kLevelByTouch = {"The arrows choose a level. Tap its name to go there.", "Les fl&egrave;ches choisissent un niveau. Touchez son nom pour y aller.",
                                 "Die Pfeile w&auml;hlen ein Level. Tippe auf den Namen, um es zu starten.", "Las flechas eligen un nivel. Toca su nombre para ir.",
                                 "Le frecce scelgono un livello. Tocca il nome per andarci."};

constexpr Words kNewKey = {"Press the new key", "Appuyez sur la nouvelle touche", "Neue Taste dr&uuml;cken", "Pulsa la nueva tecla",
                          "Premi il nuovo tasto"};
constexpr Words kCancelKey = {"Escape cancels.", "&Eacute;chap pour annuler.", "Escape bricht ab.", "Escape para cancelar.", "Esc per annullare."};
constexpr Words kKeptKey = {"The game keeps that key. Press another one.", "Le jeu garde cette touche. Choisissez-en une autre.",
                           "Diese Taste geh&ouml;rt dem Spiel. Nimm eine andere.", "El juego usa esa tecla. Pulsa otra.",
                           "Il gioco usa quel tasto. Premine un altro."};

bool IsKeyRow(ControlsRow row) { return row >= ControlsRow::KeyJump && row <= ControlsRow::KeyFly; }
bool IsMouseRow(ControlsRow row) { return row >= ControlsRow::MouseSpeed && row <= ControlsRow::InvertMouseY; }
bool IsStickRow(ControlsRow row) { return row >= ControlsRow::StickSpeed && row <= ControlsRow::InvertStickY; }

// Whether a page has this row at all. The buttons for fingers are on each, so that they can always be reached. The one for all turns the camera with the same rows for the stick and the mouse.
bool IsOn(ControlsKind kind, ControlsRow row) {
  if (row == ControlsRow::Defaults || (row >= ControlsRow::Touch && row <= ControlsRow::TouchVibration))
    return true;
  switch (kind) {
    case ControlsKind::Keyboard: return IsMouseRow(row) || IsKeyRow(row);
    case ControlsKind::Controller: return IsStickRow(row) || (row >= ControlsRow::Deadzone && row <= ControlsRow::Layout);
    case ControlsKind::All: break;
  }
  return !IsMouseRow(row) && !IsStickRow(row);
}

std::vector<int> Steps(int low, int high, int step) {
  std::vector<int> out;
  for (int v = low; v <= high; v += step)
    out.push_back(v);
  return out;
}

} // namespace

std::uint32_t RepeatMenuButtons(float seconds, const LevelLinks::Buttons& buttons, float& timer) {
  constexpr float kFirst = 0.4f, kNext = 0.09f;
  constexpr std::uint32_t kWays = MenuButton::kUp | MenuButton::kStickUp | MenuButton::kDown | MenuButton::kStickDown |
                                  MenuButton::kLeft | MenuButton::kStickLeft | MenuButton::kRight | MenuButton::kStickRight;
  std::uint32_t felt = buttons.pressed;
  if ((buttons.pressed & kWays) != 0)
    timer = kFirst;
  else if ((buttons.held & kWays) != 0 && (timer -= seconds) <= 0) {
    timer = kNext;
    felt |= buttons.held & kWays;
  }
  return felt;
}

std::vector<LevelChoice> FindPlayableLevels(const std::vector<std::string>& fileNames) {
  std::vector<LevelChoice> out;
  for (const std::string& raw : fileNames) {
    std::string lower = raw;
    for (char& c : lower)
      c = c == '/' ? '\\' : (c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
    if (!lower.starts_with("data\\levels\\") || !lower.ends_with(".atr"))
      continue;
    if (lower.find("\\frontend\\") != std::string::npos || lower.find("\\huds\\") != std::string::npos ||
        lower.find("\\cinemas\\") != std::string::npos || lower.find("\\movies\\") != std::string::npos ||
        lower.find("\\test") != std::string::npos || lower.find("objlist") != std::string::npos)
      continue;
    const std::size_t slash = lower.rfind('\\');
    const std::string stem = lower.substr(slash + 1, lower.size() - slash - 5);
    std::string label = stem;
    if (stem == "gate_beta")
      label = "Hall of Heroes";
    else if (const std::size_t w = lower.find("world"); w != std::string::npos) {
      const std::size_t wEnd = lower.find('\\', w);
      if (wEnd != std::string::npos)
        label = lower.substr(w, wEnd - w) + "/" + stem;
    }
    out.push_back({lower, std::move(label)});
  }
  std::sort(out.begin(), out.end(), [](const LevelChoice& a, const LevelChoice& b) {
    if (a.label == "Hall of Heroes") return b.label != "Hall of Heroes";
    if (b.label == "Hall of Heroes") return false;
    return a.label < b.label;
  });
  out.erase(std::unique(out.begin(), out.end(), [](const LevelChoice& a, const LevelChoice& b) { return a.file == b.file; }), out.end());
  return out;
}

static bool IsUseful(ControlsRow row) {
  if (row >= ControlsRow::TouchSize && row <= ControlsRow::TouchVibration) // of the Android app's own buttons
    return hasTouchscreen && hasPhoneButtons;
  if (row == ControlsRow::Touch && !hasTouchscreen)
    return false;
  if (row >= ControlsRow::KeyJump && row <= ControlsRow::KeyFly)
    return isOnComputer;
  const bool isForController = row == ControlsRow::Deadzone || row == ControlsRow::Rumble || row == ControlsRow::Layout || row == ControlsRow::Touch;
  return !isForController || isOnComputer || isControllerConnected;
}

ControlsKind ControlsKindNow() {
  return !isOnComputer ? ControlsKind::All : isControllerConnected ? ControlsKind::Controller : ControlsKind::Keyboard;
}

ControlsPage::ControlsPage(ControlSettings& settings, ControlsKind kind) : m_settings(settings), m_kind(kind) { FindRows(); }

void ControlsPage::FindRows() {
  m_rows.clear();
  for (int i = 0; i <= static_cast<int>(ControlsRow::Defaults); ++i)
    if (const auto row = static_cast<ControlsRow>(i); IsOn(m_kind, row) && IsUseful(row))
      m_rows.push_back(row);
}

bool ControlsPage::Show(ControlsKind kind) {
  if (kind == m_kind)
    return false;
  m_kind = kind;
  m_focus = 0;
  m_repeatsIn = std::numeric_limits<float>::infinity(); // a way that is still held changes nothing here
  keyCapture = {};
  FindRows();
  return true;
}

std::vector<int> ControlsPage::ValuesOf(ControlsRow row) const {
  if (IsKeyRow(row))
    return {};
  switch (row) {
    case ControlsRow::Sensitivity:
    case ControlsRow::StickSpeed:
    case ControlsRow::MouseSpeed: return Steps(50, 200, 10);
    case ControlsRow::Deadzone: return Steps(5, 40, 5);
    case ControlsRow::Touch: return {0, 1, 2};
    case ControlsRow::TouchSize: return Steps(80, 140, 10);
    case ControlsRow::TouchOpacity: return Steps(30, 100, 10);
    case ControlsRow::Defaults: return {};
    default: return {0, 1};
  }
}

int ControlsPage::Get(ControlsRow row) const {
  switch (row) {
    case ControlsRow::Sensitivity:
    case ControlsRow::StickSpeed: return m_settings.cameraSensitivity;
    case ControlsRow::InvertX:
    case ControlsRow::InvertStickX: return m_settings.invertCameraX;
    case ControlsRow::InvertY:
    case ControlsRow::InvertStickY: return m_settings.invertCameraY;
    case ControlsRow::MouseSpeed: return m_settings.mouseSensitivity;
    case ControlsRow::InvertMouseX: return m_settings.invertMouseX;
    case ControlsRow::InvertMouseY: return m_settings.invertMouseY;
    case ControlsRow::Deadzone: return m_settings.stickDeadzone;
    case ControlsRow::Rumble: return m_settings.controllerRumble;
    case ControlsRow::Layout: return m_settings.controllerLayout;
    case ControlsRow::Touch: return m_settings.touchButtons;
    case ControlsRow::TouchSize: return m_settings.touchSize;
    case ControlsRow::TouchOpacity: return m_settings.touchOpacity;
    case ControlsRow::TouchVibration: return m_settings.touchVibration;
    case ControlsRow::KeyJump: return static_cast<int>(m_settings.keyJump);
    case ControlsRow::KeyAttack: return static_cast<int>(m_settings.keyAttack);
    case ControlsRow::KeyCrouch: return static_cast<int>(m_settings.keyCrouch);
    case ControlsRow::KeyClaws: return static_cast<int>(m_settings.keyClaws);
    case ControlsRow::KeyLook: return static_cast<int>(m_settings.keyLook);
    case ControlsRow::KeyBehind: return static_cast<int>(m_settings.keyBehind);
    case ControlsRow::KeyReset: return static_cast<int>(m_settings.keyReset);
    case ControlsRow::KeyFly: return static_cast<int>(m_settings.keyFly);
    case ControlsRow::Defaults: break;
  }
  return 0;
}

void ControlsPage::Set(ControlsRow row, int value) {
  switch (row) {
    case ControlsRow::Sensitivity: m_settings.cameraSensitivity = m_settings.mouseSensitivity = value; break;
    case ControlsRow::InvertX: m_settings.invertCameraX = m_settings.invertMouseX = value != 0; break;
    case ControlsRow::InvertY: m_settings.invertCameraY = m_settings.invertMouseY = value != 0; break;
    case ControlsRow::StickSpeed: m_settings.cameraSensitivity = value; break;
    case ControlsRow::InvertStickX: m_settings.invertCameraX = value != 0; break;
    case ControlsRow::InvertStickY: m_settings.invertCameraY = value != 0; break;
    case ControlsRow::MouseSpeed: m_settings.mouseSensitivity = value; break;
    case ControlsRow::InvertMouseX: m_settings.invertMouseX = value != 0; break;
    case ControlsRow::InvertMouseY: m_settings.invertMouseY = value != 0; break;
    case ControlsRow::Deadzone: m_settings.stickDeadzone = value; break;
    case ControlsRow::Rumble: m_settings.controllerRumble = value != 0; break;
    case ControlsRow::Layout: m_settings.controllerLayout = value; break;
    case ControlsRow::Touch: m_settings.touchButtons = value; break;
    case ControlsRow::TouchSize: m_settings.touchSize = value; break;
    case ControlsRow::TouchOpacity: m_settings.touchOpacity = value; break;
    case ControlsRow::TouchVibration: m_settings.touchVibration = value != 0; break;
    case ControlsRow::KeyJump: m_settings.keyJump = static_cast<KeyCode>(value); break;
    case ControlsRow::KeyAttack: m_settings.keyAttack = static_cast<KeyCode>(value); break;
    case ControlsRow::KeyCrouch: m_settings.keyCrouch = static_cast<KeyCode>(value); break;
    case ControlsRow::KeyClaws: m_settings.keyClaws = static_cast<KeyCode>(value); break;
    case ControlsRow::KeyLook: m_settings.keyLook = static_cast<KeyCode>(value); break;
    case ControlsRow::KeyBehind: m_settings.keyBehind = static_cast<KeyCode>(value); break;
    case ControlsRow::KeyReset: m_settings.keyReset = static_cast<KeyCode>(value); break;
    case ControlsRow::KeyFly: m_settings.keyFly = static_cast<KeyCode>(value); break;
    case ControlsRow::Defaults: break;
  }
}

bool ControlsPage::Restore() {
  const ControlSettings before = m_settings;
  ControlSettings usual;
  const ControlsPage usualPage(usual, m_kind);
  if (m_kind == ControlsKind::All)
    m_settings = usual; // also what has no row now
  for (const ControlsRow row : m_rows)
    Set(row, usualPage.Get(row));
  return !(m_settings == before);
}

// An action that had the key gets the old one of this action.
void ControlsPage::Assign(KeyCode key) {
  const int now = Get(Focus());
  for (const ControlsRow row : m_rows)
    if (IsKeyRow(row) && row != Focus() && Get(row) == static_cast<int>(key))
      Set(row, now);
  Set(Focus(), static_cast<int>(key));
}

bool ControlsPage::CanStep(ControlsRow row, int way) const {
  if (IsKeyRow(row))
    return false; // the new key is pressed instead
  const auto values = ValuesOf(row);
  return !values.empty() && (way > 0 ? Get(row) < values.back() : Get(row) > values.front());
}

bool ControlsPage::Step(int way, bool goesAround) {
  const auto values = ValuesOf(Focus());
  if (values.empty())
    return false;
  const int now = Get(Focus());
  const auto next = way > 0 ? std::upper_bound(values.begin(), values.end(), now) : std::lower_bound(values.begin(), values.end(), now);
  int wanted = 0;
  if (way > 0 ? next != values.end() : next != values.begin())
    wanted = way > 0 ? *next : *std::prev(next);
  else if (goesAround)
    wanted = way > 0 ? values.front() : values.back();
  else
    return false;
  if (wanted == now)
    return false;
  Set(Focus(), wanted);
  return true;
}

PortPageHappened ControlsPage::Update(float seconds, const LevelLinks::Buttons& buttons) {
  constexpr std::uint32_t kUp = MenuButton::kUp | MenuButton::kStickUp, kDown = MenuButton::kDown | MenuButton::kStickDown,
                          kLeft = MenuButton::kLeft | MenuButton::kStickLeft, kRight = MenuButton::kRight | MenuButton::kStickRight;
  PortPageHappened happened;
  const std::uint32_t felt = RepeatMenuButtons(seconds, buttons, m_repeatsIn);
  if (keyCapture.isWaiting) {
    if (keyCapture.pressed) {
      happened.changed = static_cast<int>(*keyCapture.pressed) != Get(Focus());
      Assign(*keyCapture.pressed);
      keyCapture = {};
    } else if (keyCapture.isCancelled || (felt & MenuButton::kB) != 0) { // B of a controller
      keyCapture = {};
      happened.moved = true;
    }
    return happened;
  }
  if ((felt & MenuButton::kB) != 0) {
    happened.closed = true;
    return happened;
  }
  if ((felt & (kUp | kDown)) != 0) {
    m_focus = (m_focus + ((felt & kDown) != 0 ? 1 : m_rows.size() - 1)) % m_rows.size();
    happened.moved = true;
  } else if ((felt & (kLeft | kRight)) != 0) {
    happened.changed = Step((felt & kRight) != 0 ? 1 : -1, false);
  } else if ((felt & (MenuButton::kA | MenuButton::kStart)) != 0) {
    if (Focus() == ControlsRow::Defaults) {
      happened.changed = Restore();
    } else if (IsKeyRow(Focus())) {
      keyCapture = {.isWaiting = true};
      happened.moved = true;
    } else {
      happened.changed = Step(1, true);
    }
  }
  return happened;
}

std::string ControlsPage::ValueOf(ControlsRow row, int language) const {
  if (IsKeyRow(row))
    return std::string(KeyName(static_cast<KeyCode>(Get(row))));
  switch (row) {
    case ControlsRow::Sensitivity:
    case ControlsRow::StickSpeed:
    case ControlsRow::MouseSpeed:
    case ControlsRow::Deadzone: return std::to_string(Get(row)) + "%";
    case ControlsRow::Layout: return Pick(kLayouts[m_settings.controllerLayout ? 1 : 0], language);
    case ControlsRow::Touch: return Pick(kTouch[m_settings.touchButtons], language);
    case ControlsRow::TouchSize: return std::to_string(m_settings.touchSize) + "%";
    case ControlsRow::TouchOpacity: return std::to_string(m_settings.touchOpacity) + "%";
    case ControlsRow::Defaults: return {};
    default: return Pick(Get(row) != 0 ? kOn : kOff, language);
  }
}

CheatsPage::CheatsPage(Cheats& cheats, std::vector<LevelChoice> levels) : m_cheats(cheats), m_levels(std::move(levels)) {
  for (int i = 0; i <= static_cast<int>(CheatsRow::DisableAll); ++i) {
    const auto row = static_cast<CheatsRow>(i);
    if (row == CheatsRow::LevelSelect && m_levels.empty())
      continue;
    m_rows.push_back(row);
  }
  for (std::size_t i = 0; i < m_levels.size(); ++i)
    if (m_levels[i].file == m_cheats.currentLevel)
      m_levelIndex = i;
}

bool CheatsPage::CanStep(CheatsRow row, int) const {
  return row != CheatsRow::DisableAll && (row != CheatsRow::LevelSelect || m_levels.size() > 1);
}

PortPageHappened CheatsPage::Update(float seconds, const LevelLinks::Buttons& buttons) {
  constexpr std::uint32_t kUp = MenuButton::kUp | MenuButton::kStickUp, kDown = MenuButton::kDown | MenuButton::kStickDown,
                          kLeft = MenuButton::kLeft | MenuButton::kStickLeft, kRight = MenuButton::kRight | MenuButton::kStickRight;
  PortPageHappened happened;
  const std::uint32_t felt = RepeatMenuButtons(seconds, buttons, m_repeatsIn);
  if ((felt & MenuButton::kB) != 0) {
    happened.closed = true;
    return happened;
  }
  if ((felt & (kUp | kDown)) != 0) {
    m_focus = (m_focus + ((felt & kDown) != 0 ? 1 : m_rows.size() - 1)) % m_rows.size();
    happened.moved = true;
  } else if (Focus() == CheatsRow::LevelSelect && !m_levels.empty()) {
    if ((felt & (kLeft | kRight)) != 0) {
      m_levelIndex = (m_levelIndex + ((felt & kRight) != 0 ? 1 : m_levels.size() - 1)) % m_levels.size();
      happened.changed = true;
    } else if ((felt & (MenuButton::kA | MenuButton::kStart)) != 0) {
      m_cheats.warpLevel = m_levels[m_levelIndex].file;
      happened.changed = true;
      happened.closed = true;
    }
  } else if ((felt & (kLeft | kRight | MenuButton::kA | MenuButton::kStart)) != 0) {
    switch (Focus()) {
      case CheatsRow::GodMode: m_cheats.godMode = !m_cheats.godMode; happened.changed = true; break;
      case CheatsRow::FlyMode: m_cheats.flyMode = !m_cheats.flyMode; happened.changed = true; break;
      case CheatsRow::BrainDead: m_cheats.brainDeadCreatures = !m_cheats.brainDeadCreatures; happened.changed = true; break;
      case CheatsRow::InfinitePower: m_cheats.infinitePower = !m_cheats.infinitePower; happened.changed = true; break;
      case CheatsRow::LevelSelect: break;
      case CheatsRow::DisableAll:
        happened.changed = !(m_cheats == Cheats());
        m_cheats = {};
        break;
    }
  }
  return happened;
}

std::string CheatsPage::ValueOf(CheatsRow row, int language) const {
  switch (row) {
    case CheatsRow::GodMode: return Pick(m_cheats.godMode ? kOn : kOff, language);
    case CheatsRow::FlyMode: return Pick(m_cheats.flyMode ? kOn : kOff, language);
    case CheatsRow::BrainDead: return Pick(m_cheats.brainDeadCreatures ? kOn : kOff, language);
    case CheatsRow::InfinitePower: return Pick(m_cheats.infinitePower ? kOn : kOff, language);
    case CheatsRow::LevelSelect: return m_levels.empty() ? std::string() : m_levels[m_levelIndex].label;
    case CheatsRow::DisableAll: return {};
  }
  return {};
}

std::string NameOf(ControlsRow row, int language) { return Pick(kControlRows[static_cast<std::size_t>(row)].name, language); }
std::string ExplanationOf(ControlsRow row, int language) { return Pick(kControlRows[static_cast<std::size_t>(row)].explanation, language); }
std::string ControlsTitle(ControlsKind kind, int language) {
  switch (kind) {
    case ControlsKind::Keyboard: return Pick({"Keyboard", "Clavier", "Tastatur", "Teclado", "Tastiera"}, language);
    case ControlsKind::Controller: return Pick({"Controller", "Manette", "Controller", "Mando", "Controller"}, language);
    case ControlsKind::All: break;
  }
  return Pick({"Controls", "Contr&ocirc;les", "Steuerung", "Controles", "Comandi"}, language);
}

std::string NewKeyMessage(int language) { return Pick(kNewKey, language); }
std::string CancelKeyNote(int language) { return Pick(kCancelKey, language); }
std::string KeptKeyNote(int language) { return Pick(kKeptKey, language); }

static const RowWords& WordsOf(CheatsRow row) { return row == CheatsRow::FlyMode && usesTouch ? kFlyByTouch : kCheatRows[static_cast<std::size_t>(row)]; }
// What starts and ends the flight
static std::string FlyName(KeyCode flyKey) { return NamesKeys() ? std::string(KeyName(flyKey)) : "L+R"; }
std::string NameOf(CheatsRow row, int language, KeyCode flyKey) { return Fill(Pick(WordsOf(row).name, language), {FlyName(flyKey)}); }
// Cheats were not in the game as sold. A level started from here skips what the game does on the way to it, so a door may be shut
// behind Vexx or a tower not raised, and flying takes him where nothing expects him.
std::string CheatsWarning(int language) {
  return Pick({"Cheats are not part of the original game and can cause bugs.", "Les codes ne font pas partie du jeu d'origine et peuvent causer des bugs.",
               "Cheats geh&ouml;ren nicht zum Originalspiel und k&ouml;nnen Fehler verursachen.", "Los trucos no son parte del juego original y pueden causar fallos.",
               "I trucchi non fanno parte del gioco originale e possono causare errori."},
              language);
}
std::string ExplanationOf(CheatsRow row, int language, KeyCode flyKey) {
  const std::string text = Fill(Pick(row == CheatsRow::LevelSelect && usesTouch ? kLevelByTouch : WordsOf(row).explanation, language),
                                {row == CheatsRow::FlyMode ? FlyName(flyKey) : AcceptName(language)});
  return row == CheatsRow::DisableAll ? text : text + " " + CheatsWarning(language);
}
std::string CheatsTitle(int language) { return Pick({"Cheats", "Codes", "Cheats", "Trucos", "Trucchi"}, language); }

} // namespace vexxed

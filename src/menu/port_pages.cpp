#include "port_pages.hpp"

#include "files/game_text.hpp"
#include "video/flying_camera.hpp"

#include <algorithm>

namespace vexxed {
namespace {

struct Words {
  const char *english, *french, *german, *spanish, *italian;
};

std::string Pick(const Words& words, int language) {
  const char* const text = language == 3 ? words.french : language == 4 ? words.german : language == 6 ? words.spanish : language == 7 ? words.italian : words.english;
  return TranslateEscapeSequences(text);
}

constexpr Words kOff{"Off", "Non", "Aus", "No", "No"}, kOn{"On", "Oui", "An", "S&iacute;", "S&igrave;"};
constexpr Words kLayouts[] = {{"GameCube", "GameCube", "GameCube", "GameCube", "GameCube"},
                              {"Modern", "Moderne", "Modern", "Moderno", "Moderno"}};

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
    {{"Defaults", "Par d&eacute;faut", "Standard", "Predeterminado", "Predefiniti"},
     {"Brings back the usual control settings.", "R&eacute;tablit les r&eacute;glages habituels.", "Stellt die &uuml;blichen Einstellungen wieder her.",
      "Restaura los controles habituales.", "Ripristina i comandi consueti."}},
};

constexpr RowWords kCheatRows[] = {
    {{"God mode", "Invincible", "Gottmodus", "Modo dios", "Invincibile"},
     {"Enemies, fire and lava do no harm. Falls and crushing do.", "Ennemis, feu et lave sans effet. Pas les chutes.", "Gegner, Feuer und Lava schaden nicht. St&uuml;rze schon.",
      "Enemigos, fuego y lava no hieren. Las ca&iacute;das s&iacute;.", "Nemici, fuoco e lava innocui. Le cadute no."}},
    {{"Fly mode (L+R / N)", "Vol (L+R / N)", "Flugmodus (L+R / N)", "Volar (L+R / N)", "Volo (L+R / N)"},
     {"Unlocks the hidden fly cheat. Press L+R or N while playing.", "D&eacute;bloque le vol cach&eacute;. L+R ou N en jeu.",
      "Aktiviert den Flug-Cheat. Im Spiel L+R oder N dr&uuml;cken.", "Activa el vuelo oculto. Pulsa L+R o N al jugar.",
      "Attiva il volo segreto. Premi L+R o N in gioco."}},
    {{"Fly now", "Voler maintenant", "Jetzt fliegen", "Volar ahora", "Vola ora"},
     {"Switches flying on or off right away.", "Active ou coupe le vol imm&eacute;diatement.", "Schaltet Fliegen sofort ein oder aus.",
      "Activa o desactiva el vuelo al instante.", "Attiva o disattiva il volo subito."}},
    {{"Freeze enemies", "Ennemis fig&eacute;s", "Gegner einfrieren", "Enemigos quietos", "Nemici fermi"},
     {"Creatures stand idle and do not attack.", "Les cr&eacute;atures restent immobiles.", "Kreaturen stehen still und greifen nicht an.",
      "Las criaturas no se mueven ni atacan.", "Le creature restano ferme."}},
    {{"Infinite power", "Pouvoir infini", "Unendliche Kraft", "Poder infinito", "Potere infinito"},
     {"Keeps the talon power bar full.", "Garde la barre de pouvoir pleine.", "H&auml;lt die Krallenkraft immer voll.",
      "Mantiene la barra de poder llena.", "Mantiene la barra potere piena."}},
    {{"Disable all", "Tout d&eacute;sactiver", "Alle aus", "Desactivar todo", "Disattiva tutto"},
     {"Turns every cheat off.", "D&eacute;sactive tous les codes.", "Schaltet alle Cheats aus.", "Desactiva todos los trucos.",
      "Disattiva tutti i trucchi."}},
};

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

ControlsPage::ControlsPage(ControlSettings& settings) : m_settings(settings) {
  for (int i = 0; i <= static_cast<int>(ControlsRow::Defaults); ++i)
    m_rows.push_back(static_cast<ControlsRow>(i));
}

std::vector<int> ControlsPage::ValuesOf(ControlsRow row) const {
  switch (row) {
    case ControlsRow::Sensitivity: return Steps(50, 200, 10);
    case ControlsRow::Deadzone: return Steps(5, 40, 5);
    case ControlsRow::Defaults: return {};
    default: return {0, 1};
  }
}

int ControlsPage::Get(ControlsRow row) const {
  switch (row) {
    case ControlsRow::Sensitivity: return m_settings.cameraSensitivity;
    case ControlsRow::InvertX: return m_settings.invertCameraX;
    case ControlsRow::InvertY: return m_settings.invertCameraY;
    case ControlsRow::Deadzone: return m_settings.stickDeadzone;
    case ControlsRow::Rumble: return m_settings.controllerRumble;
    case ControlsRow::Layout: return m_settings.controllerLayout;
    case ControlsRow::Defaults: break;
  }
  return 0;
}

void ControlsPage::Set(ControlsRow row, int value) {
  switch (row) {
    case ControlsRow::Sensitivity: m_settings.cameraSensitivity = value; break;
    case ControlsRow::InvertX: m_settings.invertCameraX = value != 0; break;
    case ControlsRow::InvertY: m_settings.invertCameraY = value != 0; break;
    case ControlsRow::Deadzone: m_settings.stickDeadzone = value; break;
    case ControlsRow::Rumble: m_settings.controllerRumble = value != 0; break;
    case ControlsRow::Layout: m_settings.controllerLayout = value; break;
    case ControlsRow::Defaults: break;
  }
}

bool ControlsPage::CanStep(ControlsRow row, int way) const {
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
      happened.changed = !(m_settings == ControlSettings());
      m_settings = {};
    } else {
      happened.changed = Step(1, true);
    }
  }
  return happened;
}

std::string ControlsPage::ValueOf(ControlsRow row, int language) const {
  switch (row) {
    case ControlsRow::Sensitivity: return std::to_string(m_settings.cameraSensitivity) + "%";
    case ControlsRow::Deadzone: return std::to_string(m_settings.stickDeadzone) + "%";
    case ControlsRow::Layout: return Pick(kLayouts[m_settings.controllerLayout ? 1 : 0], language);
    case ControlsRow::Defaults: return {};
    default: return Pick(Get(row) != 0 ? kOn : kOff, language);
  }
}

CheatsPage::CheatsPage(Cheats& cheats) : m_cheats(cheats) {
  for (int i = 0; i <= static_cast<int>(CheatsRow::DisableAll); ++i)
    m_rows.push_back(static_cast<CheatsRow>(i));
}

bool CheatsPage::CanStep(CheatsRow row, int) const { return row != CheatsRow::DisableAll; }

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
  } else if ((felt & (kLeft | kRight | MenuButton::kA | MenuButton::kStart)) != 0) {
    switch (Focus()) {
      case CheatsRow::GodMode: m_cheats.godMode = !m_cheats.godMode; happened.changed = true; break;
      case CheatsRow::FlyMode: m_cheats.flyMode = !m_cheats.flyMode; happened.changed = true; break;
      case CheatsRow::FlyNow: m_cheats.flyNow = !m_cheats.flyNow; happened.changed = true; break;
      case CheatsRow::BrainDead: m_cheats.brainDeadCreatures = !m_cheats.brainDeadCreatures; happened.changed = true; break;
      case CheatsRow::InfinitePower: m_cheats.infinitePower = !m_cheats.infinitePower; happened.changed = true; break;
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
    case CheatsRow::FlyNow: return Pick(m_cheats.flyNow ? kOn : kOff, language);
    case CheatsRow::BrainDead: return Pick(m_cheats.brainDeadCreatures ? kOn : kOff, language);
    case CheatsRow::InfinitePower: return Pick(m_cheats.infinitePower ? kOn : kOff, language);
    case CheatsRow::DisableAll: return {};
  }
  return {};
}

std::string NameOf(ControlsRow row, int language) { return Pick(kControlRows[static_cast<std::size_t>(row)].name, language); }
std::string ExplanationOf(ControlsRow row, int language) { return Pick(kControlRows[static_cast<std::size_t>(row)].explanation, language); }
std::string ControlsTitle(int language) { return Pick({"Controls", "Contr&ocirc;les", "Steuerung", "Controles", "Comandi"}, language); }

std::string NameOf(CheatsRow row, int language) { return Pick(kCheatRows[static_cast<std::size_t>(row)].name, language); }
std::string ExplanationOf(CheatsRow row, int language) { return Pick(kCheatRows[static_cast<std::size_t>(row)].explanation, language); }
std::string CheatsTitle(int language) { return Pick({"Cheats", "Codes", "Cheats", "Trucos", "Trucchi"}, language); }

} // namespace vexxed

// In-game Keyboard, Controller and Cheats tabs shown alongside Graphics in GraphicsScreen. Without graphics. The tab of the mods is in mods_page.hpp.
#pragma once

#include "game/cheats.hpp"
#include "game/level_links.hpp"
#include "menu/control_settings.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace vexxed {

struct PortPageHappened {
  bool moved = false, changed = false, closed = false;
};

// What is pressed, and what repeats while it is held: only the ways, not A and B. `timer`: belongs to the page
std::uint32_t RepeatMenuButtons(float seconds, const LevelLinks::Buttons& buttons, float& timer);

enum class ControlsRow {
  Sensitivity, InvertX, InvertY, // of the one page of a phone: for the stick, a finger and a mouse
  StickSpeed, InvertStickX, InvertStickY, MouseSpeed, InvertMouseX, InvertMouseY,
  Deadzone, Rumble, Layout, Touch,
  TouchSize, TouchOpacity, TouchVibration, // only in the Android app
  KeyJump, KeyAttack, KeyCrouch, KeyClaws, KeyLook, KeyBehind, KeyReset, KeyFly,
  Defaults
};

// A computer shows the page for the controller while one is connected, and else the one for the keyboard with the mouse. A phone has one for all.
enum class ControlsKind { Keyboard, Controller, All };
ControlsKind ControlsKindNow();

class ControlsPage {
public:
  ControlsPage(ControlSettings& settings, ControlsKind kind);
  ~ControlsPage() { keyCapture = {}; }

  // Becomes the other page, with the first row chosen, and waits for no key any more. The settings stay. False: it is this one already
  bool Show(ControlsKind kind);
  PortPageHappened Update(float seconds, const LevelLinks::Buttons& buttons);
  const std::vector<ControlsRow>& Rows() const { return m_rows; }
  ControlsKind Kind() const { return m_kind; }
  ControlsRow Focus() const { return m_rows[m_focus]; }
  std::size_t FocusIndex() const { return m_focus; }
  void SetFocus(std::size_t row) { m_focus = row < m_rows.size() ? row : m_focus; } // for a finger
  std::string ValueOf(ControlsRow row, int language) const;
  bool CanStep(ControlsRow row, int way) const;
  bool IsWaitingForKey() const { return keyCapture.isWaiting; }

private:
  void FindRows();
  void Assign(KeyCode key);
  int Get(ControlsRow row) const;
  void Set(ControlsRow row, int value);
  bool Restore(); // the usual values of this page only. False: they were there already
  std::vector<int> ValuesOf(ControlsRow row) const;
  bool Step(int way, bool goesAround);

  ControlSettings& m_settings;
  ControlsKind m_kind;
  std::vector<ControlsRow> m_rows;
  std::size_t m_focus = 0;
  float m_repeatsIn = 0;
};

struct LevelChoice {
  std::string file;
  std::string label;
};

// Filters archive filenames down to playable level .atr files with readable short labels for Level Select.
std::vector<LevelChoice> FindPlayableLevels(const std::vector<std::string>& fileNames);

enum class CheatsRow { GodMode, FlyMode, BrainDead, InfinitePower, LevelSelect, DisableAll };

class CheatsPage {
public:
  explicit CheatsPage(Cheats& cheats, std::vector<LevelChoice> levels = {});

  PortPageHappened Update(float seconds, const LevelLinks::Buttons& buttons);
  const std::vector<CheatsRow>& Rows() const { return m_rows; }
  CheatsRow Focus() const { return m_rows[m_focus]; }
  std::size_t FocusIndex() const { return m_focus; }
  void SetFocus(std::size_t row) { m_focus = row < m_rows.size() ? row : m_focus; } // for a finger
  std::string ValueOf(CheatsRow row, int language) const;
  bool CanStep(CheatsRow row, int way) const;

private:
  Cheats& m_cheats;
  std::vector<LevelChoice> m_levels;
  std::size_t m_levelIndex = 0;
  std::vector<CheatsRow> m_rows;
  std::size_t m_focus = 0;
  float m_repeatsIn = 0;
};

std::string NameOf(ControlsRow row, int language);
std::string ExplanationOf(ControlsRow row, int language);
std::string ControlsTitle(ControlsKind kind, int language);
// While a key row waits: what to do, and what to show after a key that the game keeps
std::string NewKeyMessage(int language);
std::string CancelKeyNote(int language);
std::string KeptKeyNote(int language);

// `flyKey`: the one that the player has chosen. It is named unless a controller is connected.
std::string NameOf(CheatsRow row, int language, KeyCode flyKey = KeyCode::N);
std::string ExplanationOf(CheatsRow row, int language, KeyCode flyKey = KeyCode::N);
std::string CheatsWarning(int language); // said with every cheat: they were not in the game as sold
std::string CheatsTitle(int language);

} // namespace vexxed

// The page with the graphics settings: its rows, which of them has the focus, and what the buttons do. Without graphics.
//
//   GraphicsPage page(settings, choices);
//   each frame: const auto happened = page.Update(seconds, buttons);
//   for each of page.Rows(): NameOf(row, language), page.ValueOf(row, language)
#pragma once

#include "game/level_links.hpp"
#include "menu/graphics_settings.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace vexxed {

enum class GraphicsRow {
  Quality, Fullscreen, Window, Shape, Lines, Limit, Wait, Edges, Textures, Shadows, Distance, Field, Brightness, Bloom, Blur, Reflections, LavaGlow, Shake, Numbers, System, Defaults
};

class GraphicsPage {
public:
  // What this computer offers
  struct Choices {
    std::vector<std::array<int, 2>> windows; // from small to large
    std::vector<std::string> systems;        // as in GraphicsSettings::system. With fewer than two there is no row for them.
    bool hasWindow = true;                   // or else the game always fills the screen
    GraphicsSettings usual{};                // what the last row brings back
  };
  struct Happened {
    bool moved = false, changed = false, closed = false;
  };

  // `settings` must stay where it is. They are those that the program has started with, or `started` is.
  GraphicsPage(GraphicsSettings& settings, Choices choices, const GraphicsSettings& started);

  // Once a frame. A button that is held repeats what it does, but not A and B.
  Happened Update(float seconds, const LevelLinks::Buttons& buttons);

  const std::vector<GraphicsRow>& Rows() const { return m_rows; }
  GraphicsRow Focus() const { return m_rows[m_focus]; }
  std::size_t FocusIndex() const { return m_focus; }
  void SetFocus(std::size_t row) { m_focus = row < m_rows.size() ? row : m_focus; } // for a finger
  // In the letters of the game's fonts. `language`: see LevelLinks::Language
  std::string ValueOf(GraphicsRow row, int language) const;
  bool NeedsNewStart(GraphicsRow row) const; // until then, the old value counts
  bool IsUsed(GraphicsRow row) const;        // the size of the window does nothing while it fills the screen
  bool CanStep(GraphicsRow row, int way) const;

private:
  std::vector<int> ValuesOf(GraphicsRow row) const;
  int Get(GraphicsRow row) const;
  void Set(GraphicsRow row, int value);
  bool Step(int way, bool goesAround);

  GraphicsSettings& m_settings;
  GraphicsSettings m_started;
  Choices m_choices;
  std::vector<GraphicsRow> m_rows;
  std::size_t m_focus = 0;
  float m_repeatsIn = 0;
};

// The words of the page, in the letters of the game's fonts
std::string NameOf(GraphicsRow row, int language);
std::string ExplanationOf(GraphicsRow row, int language);
std::string NewStartNote(int language);
std::string PageTitle(int language);     // of the tab
std::string SettingsTitle(int language); // of the whole screen, with all its tabs, in the menus

} // namespace vexxed

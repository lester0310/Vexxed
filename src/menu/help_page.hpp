// The page "Help": the version, whether to look for a newer one, and the logs for a bug report. Without graphics.
#pragma once

#include "menu/port_pages.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace vexxed {

enum class HelpRow { Version, Updates, SaveLogs, OpenLogs };

class HelpPage {
public:
  enum class Saving { No, Asking, Done, Failed }; // the logs
  // What the program does for the page. Without `saveLogs` or `openLogs` there is no row for them.
  struct Host {
    std::string version;
    bool* looksForUpdates = nullptr; // must stay where it is
    std::function<std::string()> newerVersion; // empty text: none is known
    std::function<void()> openDownloads, saveLogs, openLogs;
    std::function<Saving()> saving;
    bool sharesLogs = false; // a phone also asks where to send them
  };

  explicit HelpPage(Host host);

  PortPageHappened Update(float seconds, const LevelLinks::Buttons& buttons);
  const std::vector<HelpRow>& Rows() const { return m_rows; }
  HelpRow Focus() const { return m_rows[m_focus]; }
  std::size_t FocusIndex() const { return m_focus; }
  void SetFocus(std::size_t row) { m_focus = row < m_rows.size() ? row : m_focus; } // for a finger
  std::string NameOf(HelpRow row, int language) const;
  std::string ValueOf(HelpRow row, int language) const;
  bool CanStep(HelpRow row) const { return row == HelpRow::Updates; }
  std::string Explanation(int language, bool& isNote) const; // of the row that is chosen

private:
  Host m_host;
  std::vector<HelpRow> m_rows;
  std::size_t m_focus = 0;
  float m_repeatsIn = 0;
};

std::string HelpTitle(int language);
// The notice in the main menu
std::string NewVersionText(const std::string& version, int language);
std::string OpenDownloadsText(int language);

} // namespace vexxed
